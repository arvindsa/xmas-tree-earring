# Firmware Architecture

Christmas-tree ear-ring firmware — two nRF52 boards (master + slave) that
drive identical 12-LED WS2812B strips in lock-step over a 2 Mbps ESB radio link.

---

## File structure

```
firmware/
  shared/                  -- compiled into both master and slave
    esb_protocol.h         -- single source of truth for the 6-byte ESB frame layout
    led_layout.h / .c      -- LED chain order, normalised (x,y) positions, group enum
    patterns.h / .c        -- 14 deterministic animation patterns + groups_to_leds()
    ws2812b.h / .c         -- WS2812B strip driver (nRF PWM peripheral)

  master/
    src/
      main.c               -- master main loop: button, render, show, transmit
      btn.h / btn.c        -- debounced push-button driver

  slave/
    src/
      main.c               -- slave main loop: extrapolate, render, show
      dwt_timer.h / .c     -- DWT cycle-counter millisecond timer (for tick extrapolation)

  master/pca10040/         -- SDK board config, sdk_config.h, Makefile (nRF52832 DK)
  slave/pca10056/          -- SDK board config, sdk_config.h, Makefile (nRF52840 DK)
  slave/pca10040/          -- alternate slave build for nRF52832 DK
```

---

## System overview

```
  MASTER (nRF52832 DK)                SLAVE (nRF52840 DK)
  +--------------------------+        +-------------------------+
  |  button -> pattern index |        |                         |
  |  pattern_fn(tick_ms)     |        |  pattern_fn(tick_ms)    |
  |  groups_to_leds()        |        |  groups_to_leds()       |
  |  ws2812b_show()          |  ESB   |  ws2812b_show()         |
  |  esb_write_payload() ----|------->|  (ISR updates anchor)   |
  |  nrf_delay_ms(33)        |        |  nrf_delay_ms(33)       |
  +--------------------------+        +-------------------------+
        |                                      |
   12-LED strip                           12-LED strip
```

Both boards run the **same** deterministic pattern function with the **same**
`tick_ms` value.  No pixel data is transmitted; only a 6-byte state frame is
sent once per frame.

---

## Sync algorithm

### Master

The master owns the time reference (`tick_ms`).  Each 33 ms frame it:

1. Renders the active pattern with the current `tick_ms`.
2. Drives its local WS2812B strip.
3. Transmits a 6-byte ESB packet containing `{seq, pat_idx, tick_ms}`.
4. Increments `tick_ms += 33` and sleeps 33 ms.

### ESB packet (6 bytes)

```
byte[0]    seq_num   -- wrapping uint8_t; slave uses it to count dropped frames
byte[1]    pat_idx   -- currently active pattern (0..13)
byte[2..5] tick_ms   -- master wall-clock ms, little-endian uint32_t
```

Radio: ESB DPL, pipe 0, address E7:E7:E7:E7:E7, 2 Mbps.

### Slave tick extrapolation

The slave does not maintain its own wall clock.  Instead it keeps a
**sync anchor** that is refreshed on every received packet:

```c
// In the ESB ISR (radio interrupt):
m_anchor_ms  = tick_ms;           // master time at last RX
m_anchor_cyc = dwt_timer_now_cyc(); // local DWT cycle count at last RX
m_pat_idx    = pat;
m_synced     = true;
```

In the main render loop (~33 ms later):

```c
uint32_t tick = m_anchor_ms + dwt_timer_ms_elapsed(m_anchor_cyc);
k_patterns[m_pat_idx].fn(tick, m_groups);
```

`dwt_timer_ms_elapsed()` returns `(DWT->CYCCNT - anchor_cyc) / 64000`, using
unsigned subtraction so it is correct across the 32-bit CYCCNT roll-over
(~67 s period).  This keeps the slave's rendered tick advancing smoothly
even if a packet is dropped.

### Known timing offset

Because the master transmits *after* `ws2812b_show()`, the slave's anchor is
set ~1-2 ms after the master's LEDs have already lit up.  Combined with the
slave's independent 33 ms sleep cadence, the slave can lag by up to ~35 ms.
This is visible on a high-speed camera but imperceptible in normal use.
See `DEVLOG.md` (2026-05-27) for the planned three-part fix.

---

## Pattern rendering pipeline

```
tick_ms
   |
   v
pattern_fn(tick_ms, groups[4])     -- computes one rgb_t per group
   |
   v
groups_to_leds(groups, leds[12])   -- each LED inherits its group's colour
   |
   v
apply_brightness(leds, frame[36])  -- scale R,G,B by BRIGHTNESS_PCT / 100
   |
   v
ws2812b_show(frame)                -- PWM burst to the WS2812B strip
```

### Groups

The 12 LEDs are divided into 4 concentric rings, bottom to top:

| Group | LEDs | Position |
|-------|------|----------|
| `LED_GROUP_TREE3` | 5 | base / widest ring |
| `LED_GROUP_TREE2` | 3 | middle ring |
| `LED_GROUP_TREE1` | 2 | upper ring |
| `LED_GROUP_STAR`  | 2 | star at the top |

All patterns operate on these 4 groups, not on individual LEDs.
`groups_to_leds()` maps each group colour to every LED in that group.

### Pattern catalogue (14 patterns)

| # | Name | Description |
|---|------|-------------|
| 1 | `rainbow_wipe` | Sliding rainbow; hue advances 2 per frame across groups |
| 2 | `christmas_string` | Festive palette with per-group breathing; warm-yellow star |
| 3 | `christmas_static` | Static alternating dark/light green tree + yellow star |
| 4 | `christmas_chase` | Rolling festive palette shifting one slot every 250 ms |
| 5 | `group_cascade` | Groups illuminate in sequence tree3->tree2->tree1->star (8 s cycle) |
| 6 | `y_fall` | Colour waterfall falling top -> bottom (3 s period) |
| 7 | `y_rise` | Colour waterfall rising bottom -> top (3 s period) |
| 8 | `x_sway` | Sine wave sways horizontally; green hue |
| 9 | `star_pulse` | Star pulses warm white; tree breathes dim green |
| 10 | `twinkle` | Deterministic sparkle using Knuth multiplicative hash |
| 11 | `snow_drop` | Snowflakes fall from star toward base (deterministic) |
| 12 | `heartbeat` | All groups pulse red in a double-beat pattern (1 s period) |
| 13 | `radial_from_star` | Gaussian rings expand outward from star centre (2.5 s period) |
| 14 | `off` | All LEDs off |

All patterns take `(uint32_t tick_ms, rgb_t out[4])` and are fully
deterministic from `tick_ms` -- no random state is seeded or maintained.
Floating-point maths uses single-precision (`sinf`, `expf`, etc.) to use
the Cortex-M4F FPU rather than soft-float.

---

## WS2812B driver (`shared/ws2812b.c`)

Uses the nRF52 PWM peripheral (PWM0) in `NRF_PWM_LOAD_COMMON` mode:

- PWM clock: 16 MHz, TOP = 20 -> 800 kHz bit rate (1.25 us per slot).
- Each WS2812B bit maps to one 16-bit duty word with bit 15 set (active-HIGH polarity flag):
  - Logical 0: `6  | 0x8000` -> 375 ns HIGH
  - Logical 1: `13 | 0x8000` -> 812 ns HIGH
- 24 bits per LED (G, R, B order as required by WS2812B), 12 LEDs = 288 duty words.
- 40 reset slots (50 us LOW) appended after the last bit to latch the frame.

`ws2812b_show()` blocks until the playback completes (single-shot via
`NRF_DRV_PWM_FLAG_STOP`), so the caller's timing loop is the only delay needed.

---

## Button driver (`master/src/btn.c`)

Simple falling-edge debounce state machine.  Called once per frame (~33 ms):

- If the pin level matches the last accepted stable level, reset the counter.
- Otherwise increment; when the counter reaches `debounce_ticks`, accept the
  new level and return `true` if the new stable state is LOW (pressed).

Configured with `debounce_ticks = 2` -> 66 ms debounce at 33 ms call rate.

---

## DWT timer (`slave/src/dwt_timer.c`)

Thin wrapper around the ARM Cortex-M4 DWT (Data Watchpoint and Trace) unit's
`CYCCNT` free-running 32-bit cycle counter.

- CPU clock: 64 MHz -> 64 000 cycles per millisecond.
- `dwt_timer_now_cyc()` returns the raw `DWT->CYCCNT`.
- `dwt_timer_ms_elapsed(anchor_cyc)` returns `(CYCCNT - anchor_cyc) / 64000`
  using unsigned subtraction, which is wrap-safe for windows up to ~67 s.

No hardware timer peripheral is consumed; the DWT is always available on
Cortex-M4 targets when `CoreDebug->DEMCR` TRCENA is set.

---

## Build notes

- Shared sources are symlinked (or included via Makefile `SRCS`) into both
  the master and slave builds.
- `NRF_ESB_MAX_PAYLOAD_LENGTH` must be set to 64 in both Makefiles via
  `CFLAGS += -DNRF_ESB_MAX_PAYLOAD_LENGTH=64` (the actual packet is 6 bytes;
  64 is the safe rounded-up buffer size).  See `DEVLOG.md` (2026-05-26) for
  why the SDK default of 32 silently breaks reception.
- UART log backend must be disabled (`NRF_LOG_BACKEND_UART_ENABLED = 0` in
  `sdk_config.h`) because the default UART TX pin is P0.06, the same pin
  used for WS2812B DIN.
