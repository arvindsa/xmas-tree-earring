/**
 * ws2812b.c -- WS2812B LED strip driver via the nRF PWM peripheral
 * ================================================================
 * See ws2812b.h for protocol details and usage.
 *
 * Implementation notes
 * --------------------
 * * NRF_PWM_LOAD_COMMON means all four PWM channels share one duty word.
 *   With only one output pin active, this gives the simplest encoding loop.
 *
 * * The 0x8000 bit in each duty word sets the PWM polarity flag so the
 *   peripheral emits active-HIGH pulses on the physical pin.
 *
 * * nrf_drv_pwm_simple_playback() with NRF_DRV_PWM_FLAG_STOP triggers a
 *   single sequence playback then stops the PWM clock, leaving the pin in
 *   a defined idle state (LOW after nrf_gpio_pin_clear).
 */

#include "ws2812b.h"

#include "nrf_drv_pwm.h"
#include "nrf_gpio.h"
#include "nrf_delay.h"
#include "app_error.h"

/* -- Timing --------------------------------------------------------------- */

#define PWM_CLK_TOP      20u               /* 16 MHz / 20 = 800 kHz           */
#define T0_DUTY          (6u  | 0x8000u)   /* WS2812B "0": 375 ns high        */
#define T1_DUTY          (13u | 0x8000u)   /* WS2812B "1": 812 ns high        */
#define RESET_DUTY       (0u  | 0x8000u)   /* reset: pin LOW                  */
#define RESET_CYCLES     40u               /* 40 x 1.25 us = 50 us low        */

/* -- Internal buffer ------------------------------------------------------ */

#define PWM_BUF_LEN   ((NUM_LEDS * 24u) + RESET_CYCLES)

static nrf_drv_pwm_t  m_pwm  = NRF_DRV_PWM_INSTANCE(0);
static uint16_t       m_buf[PWM_BUF_LEN];
static uint32_t       m_pin;

/* -- Public API ----------------------------------------------------------- */

void ws2812b_init(uint32_t gpio_pin)
{
    m_pin = gpio_pin;

    nrf_drv_pwm_config_t const cfg =
    {
        .output_pins  = { (uint32_t)gpio_pin,
                          NRF_DRV_PWM_PIN_NOT_USED,
                          NRF_DRV_PWM_PIN_NOT_USED,
                          NRF_DRV_PWM_PIN_NOT_USED },
        .irq_priority = APP_IRQ_PRIORITY_LOWEST,
        .base_clock   = NRF_PWM_CLK_16MHz,
        .count_mode   = NRF_PWM_MODE_UP,
        .top_value    = PWM_CLK_TOP,
        .load_mode    = NRF_PWM_LOAD_COMMON,
        .step_mode    = NRF_PWM_STEP_AUTO,
    };
    APP_ERROR_CHECK(nrf_drv_pwm_init(&m_pwm, &cfg, NULL));

    /* Pre-fill the reset tail (constant; never changes between frames). */
    for (uint32_t i = NUM_LEDS * 24u; i < PWM_BUF_LEN; i++)
    {
        m_buf[i] = RESET_DUTY;
    }
}

void ws2812b_show(uint8_t const *rgb_frame)
{
    /* Encode frame: WS2812B expects GRB byte order, MSB first per LED. */
    uint16_t *p = m_buf;
    for (uint32_t led = 0u; led < NUM_LEDS; led++)
    {
        uint8_t  r   = rgb_frame[led * 3u + 0u];
        uint8_t  g   = rgb_frame[led * 3u + 1u];
        uint8_t  b   = rgb_frame[led * 3u + 2u];
        uint32_t grb = ((uint32_t)g << 16) | ((uint32_t)r << 8) | (uint32_t)b;

        for (int bit = 23; bit >= 0; bit--)
        {
            *p++ = (grb & (1u << (uint32_t)bit)) ? T1_DUTY : T0_DUTY;
        }
    }

    /* One-shot PWM playback. */
    nrf_pwm_sequence_t const seq =
    {
        .values.p_common = m_buf,
        .length          = NRF_PWM_VALUES_LENGTH(m_buf),
        .repeats         = 0,
        .end_delay       = 0,
    };
    (void)nrf_drv_pwm_simple_playback(&m_pwm, &seq, 1, NRF_DRV_PWM_FLAG_STOP);

    /* Wait for WS2812B latch (data sheet: > 50 us low after last bit). */
    nrf_delay_us(500u);

    /* Drive DIN LOW to prevent the idle gap being interpreted as data bits. */
    nrf_gpio_pin_clear(m_pin);
}
