/**
 * main.c -- Christmas-tree ear-ring, SLAVE firmware
 *           (nRF52840 DK PCA10056  -or-  nRF52832 DK PCA10040)
 * =============================================================
 * Boot sequence
 * -------------
 *   Start HFCLK (required by ESB radio)
 *   Initialise DWT cycle counter (tick extrapolation timer)
 *   Initialise WS2812B strip; transmit blank frame to clear prior state
 *   Initialise pattern library
 *   Initialise ESB in PRX mode (pipe 0, E7:E7:E7:E7:E7, 2 Mbps)
 *   Enter main loop; sleep (__WFE) until first sync packet
 *
 * Main loop (after first sync, ~33 ms per iteration)
 * ---------------------------------------------------
 *   Extrapolate master's tick_ms:
 *       tick = m_anchor_ms + dwt_timer_ms_elapsed(m_anchor_cyc)
 *   Render active pattern with extrapolated tick (4 group colours)
 *   Expand groups -> 12 per-LED colours; apply BRIGHTNESS_PCT
 *   Drive the local WS2812B strip
 *   Log stats every 32 frames (~1 s)
 *   Sleep ~33 ms
 *
 * Sync anchor (updated in ESB ISR on every received packet)
 * ---------------------------------------------------------
 *   m_anchor_ms   <- master's tick_ms decoded from packet (uint32_t LE)
 *   m_anchor_cyc  <- DWT->CYCCNT captured at receive time
 *   m_pat_idx     <- pattern index from packet
 *   m_synced      <- true after the first valid packet
 *
 * Pin assignments
 * ---------------
 *   P0.06  WS2812B DIN (PWM0 output)
 *
 * IMPORTANT: NRF_LOG_BACKEND_UART_ENABLED must be 0 in sdk_config.h.
 *            The UART backend takes over P0.06 (WS2812B DIN).
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "sdk_common.h"
#include "nrf.h"
#include "nrf_esb.h"
#include "nrf_esb_error_codes.h"
#include "nrf_error.h"
#include "nrf_delay.h"
#include "app_util.h"
#include "app_error.h"
#include "boards.h"

#include "nrf_log.h"
#include "nrf_log_ctrl.h"
#include "nrf_log_default_backends.h"

/* Shared modules */
#include "led_layout.h"
#include "patterns.h"
#include "ws2812b.h"
#include "esb_protocol.h"

/* Slave-specific modules */
#include "dwt_timer.h"

/* -- Hardware configuration ----------------------------------------------- */

/** GPIO pin wired to WS2812B DIN. */
#define LED_PIN          NRF_GPIO_PIN_MAP(0, 6)

/** Output brightness as a percentage of full scale (0-100). */
#define BRIGHTNESS_PCT   10u

/** Render period in milliseconds (~30 Hz, matches master frame rate). */
#define FRAME_MS         33u

/* -- ESB address ---------------------------------------------------------- */

static const uint8_t k_base_addr_0[4]  = ESB_BASE_ADDR_0;
static const uint8_t k_addr_prefix0[1] = ESB_ADDR_PREFIX0;

/* -- Module state --------------------------------------------------------- */

static nrf_esb_payload_t  m_rx_payload;

static rgb_t    m_groups[LED_NUM_GROUPS]; /**< Pattern output: 4 group colours */
static rgb_t    m_leds[NUM_LEDS];          /**< Expanded per-LED colours        */
static uint8_t  m_frame[NUM_LEDS * 3u];   /**< Brightness-scaled bytes for PWM  */

/**
 * Sync anchor -- written in the ESB ISR, read in the main loop.
 * 32-bit writes are single-instruction on Cortex-M4 (atomic), so
 * no explicit critical section is required for these scalar fields.
 */
static volatile uint32_t  m_anchor_ms  = 0u;  /**< Master tick at last RX       */
static volatile uint32_t  m_anchor_cyc = 0u;  /**< DWT->CYCCNT at last RX       */
static volatile uint32_t  m_pat_idx    = 0u;  /**< Pattern index from master     */
static volatile bool      m_synced     = false; /**< True after first RX          */

/** Drop-detection statistics. */
static volatile uint8_t   m_last_seq   = 0u;
static volatile uint32_t  m_rx_count   = 0u;
static volatile uint32_t  m_drop_count = 0u;

/* -- Internal helpers ----------------------------------------------------- */

/**
 * @brief  Scale m_leds[] by BRIGHTNESS_PCT and write into m_frame[].
 */
static void apply_brightness(void)
{
    for (uint32_t i = 0u; i < NUM_LEDS; i++)
    {
        m_frame[i * 3u + 0u] = (uint8_t)(m_leds[i].r * BRIGHTNESS_PCT / 100u);
        m_frame[i * 3u + 1u] = (uint8_t)(m_leds[i].g * BRIGHTNESS_PCT / 100u);
        m_frame[i * 3u + 2u] = (uint8_t)(m_leds[i].b * BRIGHTNESS_PCT / 100u);
    }
}

/* -- ESB event handler (runs in radio ISR context) ------------------------ */

/**
 * @brief  ESB event callback.
 *
 * On RX_RECEIVED: drain the FIFO, validate each packet, and update the
 * sync anchor.  All other events are ignored.
 */
void nrf_esb_event_handler(nrf_esb_evt_t const *p_event)
{
    if (p_event->evt_id != NRF_ESB_EVENT_RX_RECEIVED)
    {
        return;
    }

    while (nrf_esb_read_rx_payload(&m_rx_payload) == NRF_SUCCESS)
    {
        /* Reject packets from unexpected pipes or with wrong length. */
        if (m_rx_payload.pipe != 0u || m_rx_payload.length != ESB_PKT_LEN)
        {
            continue;
        }

        uint8_t  seq     = m_rx_payload.data[ESB_PKT_SEQ_IDX];
        uint8_t  pat     = m_rx_payload.data[ESB_PKT_PAT_IDX];
        uint32_t tick_ms = (uint32_t) m_rx_payload.data[ESB_PKT_TICK_IDX + 0u]
                         | ((uint32_t)m_rx_payload.data[ESB_PKT_TICK_IDX + 1u] <<  8)
                         | ((uint32_t)m_rx_payload.data[ESB_PKT_TICK_IDX + 2u] << 16)
                         | ((uint32_t)m_rx_payload.data[ESB_PKT_TICK_IDX + 3u] << 24);

        /* Drop detection: count missing sequence numbers. */
        uint8_t expected = (uint8_t)(m_last_seq + 1u);
        if (m_rx_count != 0u && seq != expected)
        {
            m_drop_count += (uint8_t)(seq - expected);
        }
        m_last_seq = seq;

        /* Update the sync anchor -- capture cycle counter at receive time. */
        m_anchor_ms  = tick_ms;
        m_anchor_cyc = dwt_timer_now_cyc();
        m_pat_idx    = pat;
        m_rx_count++;
        m_synced = true;
    }
}

/* -- Clock / ESB initialisation ------------------------------------------- */

/** Start the 16 MHz crystal oscillator (required before ESB init). */
static void clocks_start(void)
{
    NRF_CLOCK->EVENTS_HFCLKSTARTED = 0;
    NRF_CLOCK->TASKS_HFCLKSTART    = 1;
    while (!NRF_CLOCK->EVENTS_HFCLKSTARTED) {}
}

/** Configure ESB as a Primary Receiver on pipe 0 at 2 Mbps. */
static void esb_init_prx(void)
{
    nrf_esb_config_t cfg   = NRF_ESB_DEFAULT_CONFIG;
    cfg.protocol           = NRF_ESB_PROTOCOL_ESB_DPL;
    cfg.bitrate            = NRF_ESB_BITRATE_2MBPS;
    cfg.event_handler      = nrf_esb_event_handler;
    cfg.mode               = NRF_ESB_MODE_PRX;
    cfg.selective_auto_ack = false;
    cfg.payload_length     = ESB_PKT_LEN;

    APP_ERROR_CHECK(nrf_esb_init(&cfg));
    APP_ERROR_CHECK(nrf_esb_set_base_address_0(k_base_addr_0));
    APP_ERROR_CHECK(nrf_esb_set_prefixes(k_addr_prefix0, 1u));
    APP_ERROR_CHECK(nrf_esb_start_rx());
}

/* -- Entry point ---------------------------------------------------------- */

int main(void)
{
    APP_ERROR_CHECK(NRF_LOG_INIT(NULL));
    NRF_LOG_DEFAULT_BACKENDS_INIT();

    clocks_start();
    dwt_timer_init();
    ws2812b_init(LED_PIN);

    /* Blank the strip immediately so any WS2812B state latched from a
     * previous session does not show while waiting for the first packet. */
    {
        static const uint8_t blank[NUM_LEDS * 3u]; /* zero-initialised */
        ws2812b_show(blank);
    }

    patterns_init(0u);
    esb_init_prx();

#if defined(BOARD_PCA10040)
    NRF_LOG_INFO("=== Christmas-tree ear-ring  SLAVE  (nRF52832 DK, PCA10040) ===");
#else
    NRF_LOG_INFO("=== Christmas-tree ear-ring  SLAVE  (nRF52840 DK, PCA10056) ===");
#endif
    NRF_LOG_INFO("%u LEDs | %u groups | PRX pipe 0  E7:E7:E7:E7:E7 on P0.06",
                 (unsigned)NUM_LEDS, (unsigned)LED_NUM_GROUPS);
    NRF_LOG_INFO("Waiting for master sync...");
    NRF_LOG_FLUSH();

    uint32_t shown = 0u;

    while (true)
    {
        /* Idle in low-power sleep until the first sync packet arrives. */
        if (!m_synced)
        {
            if (NRF_LOG_PROCESS() == false)
            {
                __WFE();
            }
            continue;
        }

        /* Extrapolate master's current tick_ms using the DWT timer.
         *    Unsigned arithmetic is wrap-safe for windows < ~67 s. */
        uint32_t tick = m_anchor_ms + dwt_timer_ms_elapsed(m_anchor_cyc);

        /* Render the active pattern (group-wise, deterministic). */
        k_patterns[m_pat_idx].fn(tick, m_groups);
        groups_to_leds(m_groups, m_leds);
        apply_brightness();

        /* Drive the WS2812B strip. */
        ws2812b_show(m_frame);
        shown++;

        /* Log stats every ~32 frames (~1 s at 30 Hz). */
        if ((shown & 0x1Fu) == 0u)
        {
            NRF_LOG_INFO("RX=%u shown=%u drops=%u seq=%u pat=%u tick=%u",
                         (unsigned)m_rx_count, (unsigned)shown,
                         (unsigned)m_drop_count, (unsigned)m_last_seq,
                         (unsigned)m_pat_idx, (unsigned)tick);
            NRF_LOG_FLUSH();
        }

        /* Sleep ~33 ms to maintain ~30 Hz render cadence. */
        nrf_delay_ms(FRAME_MS);
    }
}
