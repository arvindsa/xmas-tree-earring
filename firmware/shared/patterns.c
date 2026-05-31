/**
 * patterns.c -- LED pattern implementations for the Christmas-tree ear-ring
 * =========================================================================
 * All 14 patterns are group-wise implementations: each pattern writes exactly
 * 4 rgb_t values (one per group) into rgb_t out[LED_NUM_GROUPS].  The caller
 * uses groups_to_leds() to expand group colours into the full 12-LED frame.
 *
 * Implementation notes
 * --------------------
 * * The nRF52832 has a Cortex-M4F FPU (single-precision).  All maths uses
 *   float (not double) and the f-suffixed libm functions (sinf, expf, ...)
 *   so the toolchain emits VFP instructions rather than soft-float calls.
 *   Linked against -lm via the Makefile.
 *
 * * Math.sin / Math.cos / Math.exp from JavaScript -> sinf / expf from
 *   <math.h> (newlib-nano, --specs=nano.specs).
 *
 * * All patterns are fully deterministic from tick_ms -- no PRNG needed.
 *
 * * HSV->RGB: the integer wheel already in main.c is duplicated here as a
 *   static helper that also honours saturation and value parameters, matching
 *   the simulator's hsv() function exactly.
 *
 * * M_PI is not defined by newlib-nano under strict ANSI; use PAT_PI.
 *
 * * Group representative positions are precomputed float constants derived
 *   from the arithmetic mean of each group's LED yn / xn values.
 */

#include "patterns.h"
#include "led_layout.h"

#include <math.h>       /* sinf, fabsf, expf, fmodf */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* -- Constants ------------------------------------------------------------ */

#define PAT_PI   3.14159265f
#define PAT_2PI  6.28318530f

/* -- Colour helpers ------------------------------------------------------- */

/**
 * @brief  Full HSV -> RGB conversion matching simulator.html's hsv() function.
 *
 * @param hue  0-255 hue value (wraps every 256).
 * @param sat  0-255 saturation (255 = fully saturated).
 * @param val  0-255 value / brightness (255 = full brightness).
 * @return     8-bit RGB colour.
 *
 * When sat=255 and val=255 this is identical to hue_to_rgb() in main.c.
 */
static rgb_t hsv(uint8_t hue, uint8_t sat, uint8_t val)
{
    uint8_t region = hue / 43u;
    uint8_t rem    = (uint8_t)((hue - region * 43u) * 6u);
    uint8_t r, g, b;

    switch (region)
    {
        case 0:  r = 255;       g = rem;        b = 0;         break;
        case 1:  r = 255 - rem; g = 255;        b = 0;         break;
        case 2:  r = 0;         g = 255;        b = rem;       break;
        case 3:  r = 0;         g = 255 - rem;  b = 255;       break;
        case 4:  r = rem;       g = 0;          b = 255;       break;
        default: r = 255;       g = 0;          b = 255 - rem; break;
    }

    /* Apply saturation and value (mirrors the JS: r = ((r*s + 255*(1-s))*v)|0) */
    float s = (float)sat / 255.0f;
    float v = (float)val / 255.0f;
    rgb_t c;
    c.r = (uint8_t)(((float)r * s + 255.0f * (1.0f - s)) * v);
    c.g = (uint8_t)(((float)g * s + 255.0f * (1.0f - s)) * v);
    c.b = (uint8_t)(((float)b * s + 255.0f * (1.0f - s)) * v);
    return c;
}

/**
 * @brief  Scale all three components of @p c by float factor @p k.
 *
 * Mirrors the simulator's scale() helper.  @p k is clamped to [0, 1]; values
 * outside that range are treated as 0 or 1 respectively.
 */
static rgb_t scale(rgb_t c, float k)
{
    if (k <= 0.0f) { return (rgb_t){0u, 0u, 0u}; }
    if (k >= 1.0f) { return c; }
    return (rgb_t){
        (uint8_t)((float)c.r * k),
        (uint8_t)((float)c.g * k),
        (uint8_t)((float)c.b * k),
    };
}

/* -- Initialisation ------------------------------------------------------- */

void patterns_init(uint32_t seed)
{
    /* Patterns are fully deterministic from tick_ms; no state to seed. */
    (void)seed;
}

/* -- groups_to_leds ------------------------------------------------------- */

/**
 * @brief  Expand a group-colour array into the full per-LED frame.
 *
 * Every LED in the strip inherits the colour of the group it belongs to.
 * The group field in led_positions[] is authoritative.
 *
 * @param g    Source array of LED_NUM_GROUPS group colours.
 * @param out  Destination array of NUM_LEDS per-LED colours (fully written).
 */
void groups_to_leds(rgb_t const g[LED_NUM_GROUPS], rgb_t out[NUM_LEDS])
{
    for (uint32_t i = 0; i < NUM_LEDS; i++)
        out[i] = g[(uint32_t)led_positions[i].group];
}

/* ======================================================================== */
/*  Patterns                                                                 */
/* ======================================================================== */

/* -- 1. rainbow_wipe ------------------------------------------------------ */
/*
 * Hue step = 256/4 = 64 per group so all four groups span the full wheel.
 * hue_off = ((tick_ms/33)*2)&0xFF advances by 2 per ~33 ms frame.
 * Group g gets hue (hue_off + g*64)&0xFF at full saturation and value.
 */
void pat_rainbow_wipe(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS])
{
    const uint8_t step    = 64u;   /* 256 / LED_NUM_GROUPS */
    const uint8_t hue_off = (uint8_t)((tick_ms / 33u * 2u) & 0xFFu);

    for (uint32_t g = 0; g < LED_NUM_GROUPS; g++)
    {
        uint8_t hue = (uint8_t)((hue_off + g * step) & 0xFFu);
        out[g] = hsv(hue, 255u, 255u);
    }
}

/* -- 2. christmas_string -------------------------------------------------- */
/*
 * 4-entry palette matched to the 4 groups:
 *   TREE3 -> red, TREE2 -> green, TREE1 -> amber, STAR -> warm yellow.
 * Each group breathes independently: b = 0.55 + 0.45*sin(t/1100 + g*1.2).
 */
void pat_christmas_string(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS])
{
    static const rgb_t k_palette[LED_NUM_GROUPS] =
    {
        {255,  30,  20},    /* TREE3 -- red   */
        { 25, 220,  40},    /* TREE2 -- green */
        {255, 180,  20},    /* TREE1 -- amber */
        {255, 220,  80},    /* STAR  -- warm yellow */
    };

    float t = (float)tick_ms;
    for (uint32_t g = 0; g < LED_NUM_GROUPS; g++)
    {
        float b = 0.55f + 0.45f * sinf(t / 1100.0f + (float)g * 1.2f);
        out[g] = scale(k_palette[g], b);
    }
}

/* -- 3. christmas_static -------------------------------------------------- */
/*
 * Static assignment -- no animation.
 * TREE3 = LIGHT_GRN, TREE2 = DARK_GRN, TREE1 = LIGHT_GRN, STAR = YELLOW.
 * Alternating green tiers preserve the classic tree look; star is yellow.
 */
void pat_christmas_static(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS])
{
    static const rgb_t YELLOW    = {255, 200,  30};
    static const rgb_t LIGHT_GRN = { 25, 170,  30};
    static const rgb_t DARK_GRN  = {  4,  45,  10};
    (void)tick_ms;

    out[LED_GROUP_TREE3] = LIGHT_GRN;
    out[LED_GROUP_TREE2] = DARK_GRN;
    out[LED_GROUP_TREE1] = LIGHT_GRN;
    out[LED_GROUP_STAR]  = YELLOW;
}

/* -- 4. christmas_chase --------------------------------------------------- */
/*
 * 5-entry festive palette rotates across groups every 250 ms.
 * step = tick_ms/250; group g gets palette[(g+step)%5].
 */
static const rgb_t k_chase_palette[5] =
{
    {255,  30,  20},
    { 25, 220,  40},
    {255, 180,  20},
    { 30,  60, 255},
    {255, 200, 120},
};

void pat_christmas_chase(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS])
{
    uint32_t step = tick_ms / 250u;
    for (uint32_t g = 0; g < LED_NUM_GROUPS; g++)
    {
        out[g] = k_chase_palette[(g + step) % 5u];
    }
}

/* -- 5. group_cascade ----------------------------------------------------- */
/*
 * Groups illuminate in sequence tree3->tree2->tree1->star->star->tree1->tree2->tree3
 * over an 8 s cycle (each phase = 1 s).
 * period=8000, phase=(tick_ms%8000)/1000 (0..7).
 * asc=(phase<4), idx=asc?phase:(7-phase) -> active group index (0..3).
 * Active group -> hsv(hue,255,255); inactive -> scale(hsv(hue+128),0.05).
 */
void pat_group_cascade(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS])
{
    const uint32_t period = 8000u;
    uint32_t       phase  = (tick_ms % period) / 1000u;    /* 0..7 */
    bool           asc    = (phase < 4u);
    uint32_t       idx    = asc ? phase : (7u - phase);    /* 0..3 */

    uint8_t hue     = (uint8_t)((tick_ms / 20u) & 0xFFu);
    uint8_t hue_dim = (uint8_t)((hue + 128u) & 0xFFu);

    rgb_t bright_c = hsv(hue,     255u, 255u);
    rgb_t dim_c    = scale(hsv(hue_dim, 255u, 255u), 0.05f);

    for (uint32_t g = 0; g < LED_NUM_GROUPS; g++)
    {
        out[g] = ((uint32_t)g == idx) ? bright_c : dim_c;
    }
}

/* -- 6. y_fall ------------------------------------------------------------ */
/*
 * Colour waterfall sweeping top -> bottom over 3 s.
 * front = 1 - phase (starts at 1 = star, ends at 0 = base).
 * d = group_yn - front; bright = d>0 ? 0 : max(0, 1+d*4).
 * LEDs ahead of the front are dark; those just behind glow and fade.
 */
void pat_y_fall(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS])
{
    /* Representative yn for each group (arithmetic mean of member LEDs). */
    static const float k_group_yn[4] = {0.102f, 0.431f, 0.643f, 0.980f};

    const uint32_t period = 3000u;
    float phase = (float)(tick_ms % period) / (float)period;
    float front = 1.0f - phase;
    uint8_t hue = (uint8_t)((tick_ms / 30u) & 0xFFu);
    rgb_t c = hsv(hue, 255u, 255u);

    for (uint32_t g = 0; g < LED_NUM_GROUPS; g++)
    {
        float d = k_group_yn[g] - front;
        float bright;
        if (d > 0.0f)
        {
            bright = 0.0f;
        }
        else
        {
            bright = 1.0f + d * 4.0f;
            if (bright < 0.0f) bright = 0.0f;
        }
        out[g] = scale(c, bright);
    }
}

/* -- 7. y_rise ------------------------------------------------------------ */
/*
 * Colour waterfall sweeping bottom -> top over 3 s.
 * front = phase; d = front - group_yn; bright = d<0 ? 0 : max(0, 1-d*4).
 */
void pat_y_rise(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS])
{
    static const float k_group_yn[4] = {0.102f, 0.431f, 0.643f, 0.980f};

    const uint32_t period = 3000u;
    float phase = (float)(tick_ms % period) / (float)period;
    float front = phase;
    uint8_t hue = (uint8_t)(((tick_ms / 30u) + 80u) & 0xFFu);
    rgb_t c = hsv(hue, 255u, 255u);

    for (uint32_t g = 0; g < LED_NUM_GROUPS; g++)
    {
        float d = front - k_group_yn[g];
        float bright;
        if (d < 0.0f)
        {
            bright = 0.0f;
        }
        else
        {
            bright = 1.0f - d * 4.0f;
            if (bright < 0.0f) bright = 0.0f;
        }
        out[g] = scale(c, bright);
    }
}

/* -- 8. x_sway ------------------------------------------------------------ */
/*
 * Sine wave sweeps horizontally using each group's representative xn.
 * omega = tick_ms/600; s = 0.5 + 0.5*sin(omega + xn*PI*1.5).
 * Brightness = 0.2 + 0.8*s applied to hue-85 (yellow-green).
 */
void pat_x_sway(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS])
{
    /* Representative xn for each group. */
    static const float k_group_xn[4] = {0.529f, 0.737f, 0.545f, 0.569f};

    float omega = (float)tick_ms / 600.0f;
    rgb_t green = hsv(85u, 255u, 255u);

    for (uint32_t g = 0; g < LED_NUM_GROUPS; g++)
    {
        float s = 0.5f + 0.5f * sinf(omega + k_group_xn[g] * PAT_PI * 1.5f);
        out[g] = scale(green, 0.2f + 0.8f * s);
    }
}

/* -- 9. star_pulse -------------------------------------------------------- */
/*
 * Star pulses warm white with a half-rectified sine (500 ms period).
 * Tree groups breathe dim green on a slow 1800 ms sine.
 * star_b = 0.4 + 0.6*|sin(t/500*PI)|;  tree_b = 0.15 + 0.15*sin(t/1800*PI).
 */
void pat_star_pulse(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS])
{
    static const rgb_t WARM_WHITE = {255, 230, 180};
    float t      = (float)tick_ms;
    float star_b = 0.4f + 0.6f * fabsf(sinf(t / 500.0f * PAT_PI));
    float tree_b = 0.15f + 0.15f * sinf(t / 1800.0f * PAT_PI);
    rgb_t green  = hsv(85u, 255u, 255u);

    out[LED_GROUP_TREE3] = scale(green,      tree_b);
    out[LED_GROUP_TREE2] = scale(green,      tree_b);
    out[LED_GROUP_TREE1] = scale(green,      tree_b);
    out[LED_GROUP_STAR]  = scale(WARM_WHITE, star_b);
}

/* -- 10. twinkle (deterministic) ------------------------------------------ */
/*
 * Deterministic sparkle: each group g has its own 150 ms time slot.
 * t_offset = tick_ms + g*300; slot = t_offset/150; slot_ms = t_offset%150.
 * hash h = slot*2654435761 XOR (h>>16).
 * If (h&0xFF) > 200: sparkle with brightness fading over the slot.
 * Otherwise: dim amber base.
 */
void pat_twinkle(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS])
{
    static const rgb_t BASE = {40u, 18u, 6u};

    for (uint32_t g = 0; g < LED_NUM_GROUPS; g++)
    {
        uint32_t t_offset = tick_ms + g * 300u;
        uint32_t slot     = t_offset / 150u;
        uint32_t slot_ms  = t_offset % 150u;

        uint32_t h = slot * 2654435761u;
        h ^= h >> 16;

        if ((h & 0xFFu) > 200u)
        {
            float brightness = 1.0f - (float)slot_ms / 150.0f;
            uint8_t hue      = (uint8_t)((h >> 8) & 0xFFu);
            out[g] = scale(hsv(hue, 255u, 255u), brightness);
        }
        else
        {
            out[g] = BASE;
        }
    }
}

/* -- 11. snow_drop (deterministic) -----------------------------------------*/
/*
 * Three snowflakes launched 600 ms apart within a 1800 ms cycle fall from
 * the top (STAR, group 3) toward the bottom (TREE3, group 0).
 * Background = deep navy {3,5,12}; flake = {180,200,255}.
 * For each flake f (0,1,2): cycle=tick_ms%1800; launch=f*600.
 * age=cycle-launch; step=age/150; group=LED_NUM_GROUPS-1-step (0..3).
 * Brightness fades over each 150 ms sub-step; max-blend onto output.
 */
void pat_snow_drop(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS])
{
    static const rgb_t BG   = {  3u,   5u,  12u};
    static const rgb_t SNOW = {180u, 200u, 255u};

    /* Fill background. */
    for (uint32_t g = 0; g < LED_NUM_GROUPS; g++) out[g] = BG;

    uint32_t cycle = tick_ms % 1800u;

    for (uint32_t f = 0; f < 3u; f++)
    {
        uint32_t launch = f * 600u;
        if (cycle < launch) continue;

        uint32_t age  = cycle - launch;
        uint32_t step = age / 150u;
        if (step >= LED_NUM_GROUPS) continue;

        uint32_t grp = LED_NUM_GROUPS - 1u - step;
        float    br  = 1.0f - (float)(age % 150u) / 150.0f;
        rgb_t    c   = scale(SNOW, br);

        /* Max-blend so multiple flakes don't cancel. */
        if (c.r > out[grp].r) out[grp].r = c.r;
        if (c.g > out[grp].g) out[grp].g = c.g;
        if (c.b > out[grp].b) out[grp].b = c.b;
    }
}

/* -- 12. heartbeat -------------------------------------------------------- */
/*
 * All groups pulse red in a double-beat heartbeat pattern (1 s period).
 * p = tick_ms%1000;
 *   p<140:  b = sin(p/140 * PI)
 *   p<240:  b = 0
 *   p<380:  b = sin((p-240)/140 * PI) * 0.7
 *   else:   b = 0
 */
void pat_heartbeat(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS])
{
    static const rgb_t RED = {255u, 30u, 30u};
    uint32_t p = tick_ms % 1000u;
    float b = 0.0f;

    if (p < 140u)
    {
        b = sinf((float)p / 140.0f * PAT_PI);
    }
    else if (p < 240u)
    {
        b = 0.0f;
    }
    else if (p < 380u)
    {
        b = sinf((float)(p - 240u) / 140.0f * PAT_PI) * 0.7f;
    }
    /* else b = 0 (already) */

    if (b < 0.0f) b = 0.0f;
    rgb_t c = scale(RED, b);
    for (uint32_t g = 0; g < LED_NUM_GROUPS; g++) out[g] = c;
}

/* -- 13. radial_from_star ------------------------------------------------- */
/*
 * Gaussian rings expand outward from the star with a 2.5 s period.
 * Normalised distances from star centre (STAR=0, TREE3=1):
 *   k_dist = {1.000, 0.653, 0.384, 0.000}
 * phase=(tick_ms%2500)/2500; x=fmod(dist-phase+1,1); b=exp(-(x*4)^2).
 */
void pat_radial_from_star(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS])
{
    /* Normalised distance from star centre: TREE3 farthest, STAR = 0. */
    static const float k_dist[4] = {1.000f, 0.653f, 0.384f, 0.000f};

    const uint32_t period = 2500u;
    float phase  = (float)(tick_ms % period) / (float)period;
    uint8_t hue  = (uint8_t)((tick_ms / 25u) & 0xFFu);

    for (uint32_t g = 0; g < LED_NUM_GROUPS; g++)
    {
        float x  = fmodf(k_dist[g] - phase + 1.0f, 1.0f);
        float xp = x * 4.0f;
        float b  = expf(-(xp * xp));
        out[g] = scale(hsv(hue, 255u, 255u), b);
    }
}

/* -- 14. off -------------------------------------------------------------- */

void pat_off(uint32_t tick_ms, rgb_t out[LED_NUM_GROUPS])
{
    (void)tick_ms;
    static const rgb_t BLACK = {0u, 0u, 0u};
    for (uint32_t g = 0; g < LED_NUM_GROUPS; g++) out[g] = BLACK;
}

/* -- Dispatch table ------------------------------------------------------- */

const pattern_t k_patterns[NUM_PATTERNS] =
{
    { "rainbow_wipe",     pat_rainbow_wipe     },
    { "christmas_string", pat_christmas_string },
    { "christmas_static", pat_christmas_static },
    { "christmas_chase",  pat_christmas_chase  },
    { "group_cascade",    pat_group_cascade    },
    { "y_fall",           pat_y_fall           },
    { "y_rise",           pat_y_rise           },
    { "x_sway",           pat_x_sway           },
    { "star_pulse",       pat_star_pulse       },
    { "twinkle",          pat_twinkle          },
    { "snow_drop",        pat_snow_drop        },
    { "heartbeat",        pat_heartbeat        },
    { "radial_from_star", pat_radial_from_star },
    { "off",              pat_off              },
};
