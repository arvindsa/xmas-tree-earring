/**
 * main.c -- Christmas-tree ear-ring, MASTER firmware (nRF52832, PCA10040)
 * =======================================================================
 * Boot sequence
 * -------------
 *   Start HFCLK (16 MHz crystal oscillator -- required by ESB radio)
 *   Initialise WS2812B driver and button
 *   Initialise ESB in PTX mode (pipe 0, E7:E7:E7:E7:E7, 2 Mbps)
 *   Initialise pattern library
 *   Enter 30 Hz main loop
 *
 * Main loop (~33 ms per iteration)
 * ---------------------------------
 *   Poll button  -> advance pattern on confirmed press
 *   Render pattern -> 4 group colours (group-wise, deterministic)
 *   Expand groups -> 12 per-LED colours; apply BRIGHTNESS_PCT
 *   Drive local WS2812B strip
 *   Transmit 6-byte state frame to slave via ESB
 *   RTT heartbeat log every 32 frames (~1 s)
 *
 * ESB state frame (6 bytes, pipe 0, DPL):
 *   byte[0]     seq_num  -- drop-detection counter
 *   byte[1]     pat_idx  -- active pattern index
 *   byte[2..5]  tick_ms  -- master's ms counter, little-endian uint32_t
 *
 * The slave replicates the same visual output by running the same
 * deterministic pattern function with the received tick_ms, extrapolated
 * locally with a DWT cycle counter between packets.
 *
 * Pin assignments
 * ---------------
 *   P0.06  WS2812B DIN  (PWM0 output)
 *   P0.19  Push-button  (active-LOW, external pull-up)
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
#include "nrf_error.h"
#include "nrf_esb_error_codes.h"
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

/* Master-specific modules */
#include "btn.h"

/* -- Hardware configuration ----------------------------------------------- */

/** GPIO pin wired to WS2812B DIN (also used by UART backend -- keep UART off). */
#define LED_PIN          NRF_GPIO_PIN_MAP(0, 6)

/** GPIO pin wired to the mode-select push-button (active-LOW, ext. pull-up). */
#define BTN_PIN          NRF_GPIO_PIN_MAP(0, 19)

/** Output brightness as a percentage of full scale (0-100). */
#define BRIGHTNESS_PCT   10u

/** Frame period in milliseconds (~30 Hz). */
#define FRAME_MS         33u

/** Debounce window in frames (2 x 33 ms ~ 66 ms). */
#define BTN_DEBOUNCE     2u

/* -- ESB address ---------------------------------------------------------- */

static const uint8_t k_base_addr_0[4]  = ESB_BASE_ADDR_0;
static const uint8_t k_addr_prefix0[1] = ESB_ADDR_PREFIX0;

/* -- Module state --------------------------------------------------------- */

static nrf_esb_payload_t  m_tx_payload;

static rgb_t    m_groups[LED_NUM_GROUPS]; /**< Pattern output: 4 group colours */
static rgb_t    m_leds[NUM_LEDS];          /**< Expanded per-LED colours        */
static uint8_t  m_frame[NUM_LEDS * 3u];   /**< Brightness-scaled bytes for PWM  */

static uint32_t m_tick_ms = 0u;  /**< Wall-clock ms since boot (master time base) */
static uint32_t m_pat_idx = 0u;  /**< Currently active pattern index              */

/* -- Internal helpers ----------------------------------------------------- */

/**
 * @brief  Scale m_leds[] by BRIGHTNESS_PCT and write into m_frame[].
 *
 * Full-scale channel values (0-255) are multiplied by BRIGHTNESS_PCT/100
 * using integer arithmetic before being sent to the PWM driver.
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

/**
 * @brief  Switch to a new pattern and log the change.
 *
 * @param idx  New pattern index (0 .. NUM_PATTERNS-1).
 */
static void set_pattern(uint32_t idx)
{
    m_pat_idx = idx;
    NRF_LOG_INFO("Pattern -> [%u/%u] %s",
                 (unsigned)(idx + 1u), (unsigned)NUM_PATTERNS,
                 k_patterns[idx].name);
    NRF_LOG_FLUSH();
}

/* -- ESB ------------------------------------------------------------------ */

/**
 * @brief  ESB event callback (runs in radio ISR context).
 *
 * TX_SUCCESS is silently ignored.  TX_FAILED flushes and restarts the TX
 * queue so the next frame attempt proceeds immediately.
 */
void nrf_esb_event_handler(nrf_esb_evt_t const *p_event)
{
    switch (p_event->evt_id)
    {
        case NRF_ESB_EVENT_TX_SUCCESS:
            break;

        case NRF_ESB_EVENT_TX_FAILED:
            (void)nrf_esb_flush_tx();
            (void)nrf_esb_start_tx();
            break;

        default:
            break;
    }
}

/** Start the 16 MHz crystal oscillator (required before ESB init). */
static void clocks_start(void)
{
    NRF_CLOCK->EVENTS_HFCLKSTARTED = 0;
    NRF_CLOCK->TASKS_HFCLKSTART    = 1;
    while (!NRF_CLOCK->EVENTS_HFCLKSTARTED) {}
}

/** Configure ESB as a Primary Transmitter on pipe 0 at 2 Mbps. */
static void esb_init_ptx(void)
{
    nrf_esb_config_t cfg   = NRF_ESB_DEFAULT_CONFIG;
    cfg.protocol           = NRF_ESB_PROTOCOL_ESB_DPL;
    cfg.retransmit_delay   = 600;
    cfg.retransmit_count   = 2;
    cfg.bitrate            = NRF_ESB_BITRATE_2MBPS;
    cfg.event_handler      = nrf_esb_event_handler;
    cfg.mode               = NRF_ESB_MODE_PTX;
    cfg.selective_auto_ack = false;
    cfg.payload_length     = ESB_PKT_LEN;

    APP_ERROR_CHECK(nrf_esb_init(&cfg));
    APP_ERROR_CHECK(nrf_esb_set_base_address_0(k_base_addr_0));
    APP_ERROR_CHECK(nrf_esb_set_prefixes(k_addr_prefix0, 1u));
}

/* -- Entry point ---------------------------------------------------------- */

int main(void)
{
    APP_ERROR_CHECK(NRF_LOG_INIT(NULL));
    NRF_LOG_DEFAULT_BACKENDS_INIT();

    clocks_start();
    ws2812b_init(LED_PIN);
    btn_init(BTN_PIN, BTN_DEBOUNCE);
    esb_init_ptx();
    patterns_init(0u);

    NRF_LOG_INFO("=== Christmas-tree ear-ring  MASTER  (nRF52832) ===");
    NRF_LOG_INFO("%u patterns | %u LEDs | %u groups | %u ms/frame | %u%% brightness",
                 (unsigned)NUM_PATTERNS, (unsigned)NUM_LEDS,
                 (unsigned)LED_NUM_GROUPS, (unsigned)FRAME_MS,
                 (unsigned)BRIGHTNESS_PCT);
    NRF_LOG_INFO("First pattern: %s", k_patterns[0].name);
    NRF_LOG_FLUSH();

    uint8_t seq = 0u;

    while (true)
    {
        /* Button: advance to the next pattern on a confirmed press. */
        if (btn_tick())
        {
            set_pattern((m_pat_idx + 1u) % NUM_PATTERNS);
        }

        /* Render the active pattern.
         *    All patterns write 4 group colours; output is full-scale (0-255). */
        k_patterns[m_pat_idx].fn(m_tick_ms, m_groups);

        /* Expand group colours to per-LED values, then scale to BRIGHTNESS_PCT. */
        groups_to_leds(m_groups, m_leds);
        apply_brightness();

        /* Drive the local WS2812B strip. */
        ws2812b_show(m_frame);

        /* Broadcast state frame to slave (seq, pat_idx, tick_ms). */
        m_tx_payload.length                       = ESB_PKT_LEN;
        m_tx_payload.pipe                         = 0u;
        m_tx_payload.noack                        = false;
        m_tx_payload.data[ESB_PKT_SEQ_IDX]        = seq;
        m_tx_payload.data[ESB_PKT_PAT_IDX]        = (uint8_t)m_pat_idx;
        m_tx_payload.data[ESB_PKT_TICK_IDX + 0u]  = (uint8_t)(m_tick_ms >>  0);
        m_tx_payload.data[ESB_PKT_TICK_IDX + 1u]  = (uint8_t)(m_tick_ms >>  8);
        m_tx_payload.data[ESB_PKT_TICK_IDX + 2u]  = (uint8_t)(m_tick_ms >> 16);
        m_tx_payload.data[ESB_PKT_TICK_IDX + 3u]  = (uint8_t)(m_tick_ms >> 24);

        if (nrf_esb_write_payload(&m_tx_payload) != NRF_SUCCESS)
        {
            NRF_LOG_WARNING("ESB TX queue full (seq=%u)", (unsigned)seq);
        }

        /* RTT heartbeat every 32 frames (~1 s). */
        if ((seq & 0x1Fu) == 0u)
        {
            NRF_LOG_INFO("seq=%3u  t=%6u ms  pat=[%u] %s",
                         (unsigned)seq, (unsigned)m_tick_ms,
                         (unsigned)m_pat_idx, k_patterns[m_pat_idx].name);
            NRF_LOG_FLUSH();
        }

        seq++;
        m_tick_ms += FRAME_MS;
        nrf_delay_ms(FRAME_MS);
    }
}
