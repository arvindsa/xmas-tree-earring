/**
 * led_layout.h -- Christmas-tree ear-ring LED geometry
 * ====================================================
 * Single source of truth for the physical position and group membership of
 * every LED in the 12-LED WS2812B strip.  Shared by master and slave.
 *
 * Chain order (wire index 0..11):
 *   D1 -> D2 -> D4 -> D5 -> D6 -> D8 -> D9 -> D7 -> D10 -> D12 -> D13 -> D11
 *
 * Positions derived from pcb/christmas-tree-ear-ring-bottom-pos.csv.
 * Coordinates are normalised to uint8_t:
 *   xn  0 = left-most LED,  255 = right-most LED  (horizontal)
 *   yn  0 = bottom of tree, 255 = top (star)       (vertical, inverted)
 *
 * Groups (bottom -> top):
 *   LED_GROUP_TREE3  -- 5 LEDs, widest ring at the base
 *   LED_GROUP_TREE2  -- 3 LEDs, middle ring
 *   LED_GROUP_TREE1  -- 2 LEDs, upper ring
 *   LED_GROUP_STAR   -- 2 LEDs, the star at the top
 *
 * All 14 animation patterns are group-wise: they compute one colour per
 * group (4 values) and groups_to_leds() expands those into the 12-LED frame.
 */

#ifndef LED_LAYOUT_H__
#define LED_LAYOUT_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* -- Group enum ----------------------------------------------------------- */

/** Tree section, ordered bottom -> top. */
typedef enum
{
    LED_GROUP_TREE3 = 0,   /**< 5 LEDs -- base / widest ring  */
    LED_GROUP_TREE2 = 1,   /**< 3 LEDs -- middle ring         */
    LED_GROUP_TREE1 = 2,   /**< 2 LEDs -- upper ring          */
    LED_GROUP_STAR  = 3,   /**< 2 LEDs -- star at the top     */
} led_group_t;

/** Total number of distinct groups. */
#define LED_NUM_GROUPS  4u

/* -- Position struct ------------------------------------------------------ */

/**
 * @brief  Physical position and group for one LED.
 *
 * xn and yn are normalised to 0-255.  Patterns scale them to float [0,1]
 * only when needed.
 *
 * Array index in led_positions[] matches the WS2812B chain index (0 = first
 * LED clocked out by the PWM peripheral).
 */
typedef struct
{
    uint8_t     xn;     /**< Normalised X: 0 = leftmost,  255 = rightmost */
    uint8_t     yn;     /**< Normalised Y: 0 = bottom,    255 = top (star) */
    led_group_t group;  /**< Tree section this LED belongs to              */
} led_pos_t;

/* -- Layout table --------------------------------------------------------- */

/** Number of LEDs in the strip. */
#define NUM_LEDS  12u

/**
 * @brief  LED positions in chain order.
 *
 * Chain: D1, D2, D4, D5, D6, D8, D9, D7, D10, D12, D13, D11
 *
 * Declared const so it lives in flash; no RAM cost at runtime.
 */
extern const led_pos_t led_positions[NUM_LEDS];

#ifdef __cplusplus
}
#endif

#endif /* LED_LAYOUT_H__ */
