/**
 * btn.c -- Debounced push-button driver (active-LOW, external pull-up)
 * ====================================================================
 * See btn.h for interface documentation.
 *
 * State machine:
 *   Each call to btn_tick() reads the GPIO pin.
 *   * If the level matches the last accepted stable level -> reset counter.
 *   * Otherwise increment counter; when counter reaches debounce_ticks:
 *       - accept the new level as stable
 *       - if the new level is LOW (button pressed) -> return true once
 */

#include "btn.h"
#include "nrf_gpio.h"

static uint32_t m_pin   = 0u;
static uint8_t  m_ticks = 2u;   /* debounce window in samples              */
static uint8_t  m_count = 0u;   /* consecutive samples in transitioning state */
static bool     m_prev  = true; /* last stable level (HIGH = released)     */

void btn_init(uint32_t gpio_pin, uint8_t debounce_ticks)
{
    m_pin   = gpio_pin;
    m_ticks = (debounce_ticks > 0u) ? debounce_ticks : 1u;
    m_count = 0u;
    m_prev  = true;   /* assume button is released at boot */
    nrf_gpio_cfg_input(gpio_pin, NRF_GPIO_PIN_NOPULL); /* external pull-up */
}

bool btn_tick(void)
{
    bool cur  = (bool)nrf_gpio_pin_read(m_pin);
    bool fire = false;

    if (cur == m_prev)
    {
        m_count = 0u;   /* stable -- reset transition counter */
    }
    else
    {
        if (++m_count >= m_ticks)
        {
            m_prev  = cur;
            m_count = 0u;
            fire    = !cur;   /* active-LOW: fire on confirmed LOW (pressed) */
        }
    }
    return fire;
}
