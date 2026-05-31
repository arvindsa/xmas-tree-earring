/**
 * btn.h -- Debounced push-button driver (active-LOW, external pull-up)
 * ====================================================================
 * Single-button state machine with configurable debounce window.
 * Call btn_tick() once per frame interval; it returns true exactly once
 * per confirmed press (falling edge after debounce).
 *
 * "Confirmed" means the pin level has been stable in its new state for at
 * least debounce_ticks consecutive btn_tick() calls.
 *
 * Example -- 66 ms debounce at a 33 ms call rate:
 *   btn_init(NRF_GPIO_PIN_MAP(0, 19), 2);
 *   ...
 *   if (btn_tick()) { advance_pattern(); }
 */

#ifndef BTN_H__
#define BTN_H__

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  Initialise the button module.
 *
 * Configures @p gpio_pin as an input with no internal pull (an external
 * pull-up resistor is assumed).
 *
 * @param gpio_pin       GPIO pin (e.g. NRF_GPIO_PIN_MAP(0, 19)).
 * @param debounce_ticks Minimum consecutive samples in the pressed state
 *                       before the press is accepted.
 */
void btn_init(uint32_t gpio_pin, uint8_t debounce_ticks);

/**
 * @brief  Sample the button and advance the debounce state machine.
 *
 * Must be called at a regular interval (typically once per frame, ~33 ms).
 *
 * @return true if a confirmed press (falling edge) was detected this call.
 */
bool btn_tick(void);

#ifdef __cplusplus
}
#endif

#endif /* BTN_H__ */
