/**
 * patterns.h -- LED pattern library for the 12-LED Christmas-tree ear-ring
 * =========================================================================
 * Shared by master and slave.
 * Defines the @ref rgb_t colour type, the @ref pattern_fn_t function pointer
 * type, and declarations for all 14 group-wise patterns.
 *
 * All patterns are GROUP-WISE: every function writes exactly LED_NUM_GROUPS
 * (4) rgb_t values -- one colour per LED group -- into rgb_t out[LED_NUM_GROUPS].
 * The caller expands group colours to per-LED values with groups_to_leds().
 *
 * Pattern function signature:
 *   void fn(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS])
 *
 *   @p tick_ms  -- wall-clock milliseconds (monotonically increasing uint32_t;
 *                 wraps after ~49 days, not a concern for an earring).
 *                 ALL patterns are fully deterministic from tick_ms alone --
 *                 no PRNG state is maintained.
 *   @p out      -- caller-allocated array of LED_NUM_GROUPS rgb_t; fully
 *                 overwritten by every pattern call.
 *
 * Output values are full-scale (0-255).  The caller applies the global
 * brightness percentage before the PWM buffer.
 *
 * Initialisation:
 *   Call patterns_init() once at boot.  The seed argument is ignored (kept
 *   for API compatibility); no internal state needs to be seeded.
 */

#ifndef PATTERNS_H__
#define PATTERNS_H__

#include <stdint.h>
#include "led_layout.h"

#ifdef __cplusplus
extern "C" {
#endif

/* -- Colour type ---------------------------------------------------------- */

/** One LED's 8-bit RGB colour in R,G,B component order. */
typedef struct
{
    uint8_t r;
    uint8_t g;
    uint8_t b;
} rgb_t;

/* -- Pattern function type ------------------------------------------------ */

/**
 * @brief  Group-wise pattern rendering function.
 *
 * @param[in]  tick_ms  Milliseconds since boot (deterministic input).
 * @param[out] out      Output frame; exactly LED_NUM_GROUPS entries written.
 */
typedef void (*pattern_fn_t)(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS]);

/* -- Pattern table entry -------------------------------------------------- */

typedef struct
{
    const char   *name;
    pattern_fn_t  fn;
} pattern_t;

/* -- Dispatch table (defined in patterns.c) ------------------------------- */

#define NUM_PATTERNS  14u

extern const pattern_t k_patterns[NUM_PATTERNS];

/* -- Initialisation ------------------------------------------------------- */

/**
 * @brief  Initialise pattern state.  Must be called once before any pattern
 *         function.  The seed is ignored; all patterns are fully deterministic
 *         from tick_ms.
 *
 * @param seed  Ignored.  Kept for API compatibility.
 */
void patterns_init(uint32_t seed);

/* -- Helper: expand group colours to full per-LED frame ------------------- */

/**
 * @brief  Expand a group-colour array into the full per-LED frame.
 *
 * Every LED inherits the colour of the group it belongs to.
 *
 * @param g    Source: LED_NUM_GROUPS group colours.
 * @param out  Destination: NUM_LEDS per-LED colours (fully overwritten).
 */
void groups_to_leds(rgb_t const g[LED_NUM_GROUPS], rgb_t out[NUM_LEDS]);

/* -- Pattern functions (14 total) ----------------------------------------- */

/** Sliding rainbow: hue advances +2 per 33 ms frame, spread across groups. */
void pat_rainbow_wipe    (uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS]);

/** Festive palette with per-group breathing; star group glows warm yellow. */
void pat_christmas_string(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS]);

/** Static alternating dark/light green tree + yellow star -- no animation. */
void pat_christmas_static(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS]);

/** Rolling festive palette: colour assignment shifts by one slot every 250 ms. */
void pat_christmas_chase (uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS]);

/** Groups illuminate in sequence tree3->tree2->tree1->star->star->tree1->tree2->tree3 (8 s cycle). */
void pat_group_cascade   (uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS]);

/** Colour waterfall falling top -> bottom with a 3 s period. */
void pat_y_fall          (uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS]);

/** Colour waterfall rising bottom -> top with a 3 s period. */
void pat_y_rise          (uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS]);

/** Sine wave sways across the tree horizontally; green hue. */
void pat_x_sway          (uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS]);

/** Star pulses warm white; tree breathes dim green in the background. */
void pat_star_pulse      (uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS]);

/** Deterministic sparkle with per-group time-slots and Knuth hash. */
void pat_twinkle         (uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS]);

/** Blue-tinted snowflakes fall from star toward base (deterministic). */
void pat_snow_drop       (uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS]);

/** All groups pulse red in a double-beat heartbeat pattern (1 s period). */
void pat_heartbeat       (uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS]);

/** Gaussian rings expand outward from the star centre (2.5 s period). */
void pat_radial_from_star(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS]);

/** All LEDs off. */
void pat_off             (uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS]);

#ifdef __cplusplus
}
#endif

#endif /* PATTERNS_H__ */
