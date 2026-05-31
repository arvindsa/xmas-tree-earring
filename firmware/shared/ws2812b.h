/**
 * ws2812b.h -- WS2812B LED strip driver via the nRF PWM peripheral
 * ================================================================
 * Thin module that owns one PWM instance (PWM0) and a static
 * duty-cycle buffer sized for NUM_LEDS (from led_layout.h).
 *
 * Protocol:
 *   800 kHz one-wire NZR; GRB byte order, MSB first per LED.
 *   16 MHz PWM clock, TOP = 20 -> 1.25 us period.
 *     T0: 6 ticks high  (0.375 us) -- logical 0
 *     T1: 13 ticks high (0.8125 us) -- logical 1
 *   40 reset slots (50 us low) appended after the last bit.
 *
 * Usage:
 *   ws2812b_init(LED_PIN);     // once at boot
 *   ws2812b_show(rgb_frame);   // once per frame; NUM_LEDS x {R,G,B} bytes
 *
 * After ws2812b_show() the GPIO DIN pin is driven LOW so the inter-frame
 * idle gap does not inject phantom bits into the WS2812B shift register.
 */

#ifndef WS2812B_H__
#define WS2812B_H__

#include <stdint.h>
#include "led_layout.h"   /* NUM_LEDS */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  Initialise PWM0 for WS2812B signalling.
 *
 * Must be called once after clocks_start().
 *
 * @param gpio_pin  GPIO pin wired to the strip DIN line
 *                  (use NRF_GPIO_PIN_MAP(port, pin)).
 */
void ws2812b_init(uint32_t gpio_pin);

/**
 * @brief  Transmit one full frame to the LED strip.
 *
 * Encodes @p rgb_frame into the PWM buffer, triggers one-shot PWM
 * playback, waits 500 us for the WS2812B latch, then drives DIN LOW.
 * Blocks until the transmission is complete.
 *
 * @param rgb_frame  NUM_LEDS x 3 bytes in R, G, B order (0-255 full scale).
 *                   The caller is responsible for any brightness scaling
 *                   before passing the frame here.
 */
void ws2812b_show(uint8_t const *rgb_frame);

#ifdef __cplusplus
}
#endif

#endif /* WS2812B_H__ */
