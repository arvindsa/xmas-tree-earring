# Firmware — Christmas-tree Ear-ring

Production firmware for the 12-LED WS2812B Christmas-tree ear-ring.
Two nRF52-series boards communicate over Enhanced ShockBurst (ESB) so both
strips display the same animation in real time.

## Architecture

```
 ┌─────────────────────────────────────┐     ESB 2 Mbps     ┌───────────────────────────────────────┐
 │  MASTER  (nRF52832, PCA10040)       │ ─────────────────► │  SLAVE  (nRF52840 or nRF52832 DK)     │
 │                                     │  6-byte state frame │                                       │
 │  • Runs pattern fn(tick_ms)         │  [seq][pat][tick]   │  • Receives (pat_idx, tick_ms)        │
 │  • Drives WS2812B strip via PWM0    │                     │  • Extrapolates tick with DWT timer   │
 │  • Button cycles patterns           │                     │  • Runs same deterministic pattern fn │
 │  • Broadcasts state @ ~30 Hz        │                     │  • Drives local WS2812B strip         │
 └─────────────────────────────────────┘                     └───────────────────────────────────────┘
```

### Key design choices

| Decision | Detail |
|----------|--------|
| **State-sync, not pixel-sync** | The master sends `(pat_idx, tick_ms)` — 6 bytes — not 36 bytes of RGB pixel data. Each board renders locally from the same deterministic function. |
| **Group-wise patterns** | All 14 patterns compute one colour per LED group (4 groups × 3 channels = 12 bytes), then `groups_to_leds()` expands to 12 LEDs. Simple, efficient, visually identical on both boards. |
| **DWT extrapolation** | The slave uses `DWT->CYCCNT` (64 MHz free-running counter) to estimate the master's `tick_ms` between packets, keeping animation smooth during radio gaps. |
| **Deterministic patterns** | All patterns — including `twinkle` and `snow_drop` — are pure functions of `tick_ms`. No PRNG state; both boards always agree. |

## Directory layout

```
firmware/
├── README.md               ← you are here
│
├── shared/                 ← code compiled into both master and slave
│   ├── esb_protocol.h      ← ESB frame offsets and pipe address macros
│   ├── ws2812b.h / .c      ← WS2812B PWM driver (one strip, PWM0)
│   ├── led_layout.h / .c   ← LED chain positions + group assignments
│   ├── patterns.h / .c     ← 14 group-wise animation patterns
│
├── master/                 ← PTX — drives strip and broadcasts state
│   ├── README.md
│   ├── src/
│   │   ├── main.c          ← boot, main loop, button, ESB TX
│   │   ├── btn.h / .c      ← debounced active-LOW push-button
│   └── pca10040/blank/
│       ├── armgcc/         ← Makefile, linker script, .gitignore
│       └── config/         ← sdk_config.h (UART backend disabled)
│
└── slave/                  ← PRX — receives state, renders locally
    ├── README.md
    ├── src/
    │   ├── main.c          ← boot, ESB RX, DWT extrapolation, render loop
    │   ├── dwt_timer.h/.c  ← Cortex-M4 DWT cycle-counter ms timer
    ├── pca10040/blank/     ← nRF52832 DK build
    │   ├── armgcc/
    │   └── config/
    └── pca10056/blank/     ← nRF52840 DK build
        ├── armgcc/
        └── config/
```

## Building

### Prerequisites

- `arm-none-eabi-gcc` (GCC 10+ recommended)
- `nRF5 SDK 17.1.0` — export the path:
  ```bash
  export NRF5_SDK_PATH=/path/to/nRF5_SDK_17.1.0_ddde560
  ```
- `nrfjprog` — for flashing

### Master (nRF52832 DK)

```bash
cd firmware/master/pca10040/blank/armgcc
make                        # build
make flash                  # build + flash (one DK connected)
make flash_snr SNR=<serial> # build + flash by J-Link serial
```

### Slave — nRF52840 DK (recommended)

```bash
cd firmware/slave/pca10056/blank/armgcc
make
make flash_snr SNR=1050202145   # J-Link serial for nRF52840 DK
```

### Slave — nRF52832 DK (alternative)

```bash
cd firmware/slave/pca10040/blank/armgcc
make
make flash
```

## ESB frame format

```
byte[0]     seq_num   uint8   drop-detection counter (wraps 0..255)
byte[1]     pat_idx   uint8   active pattern (0..13)
byte[2..5]  tick_ms   uint32  master's ms counter, little-endian
─────────────────────────────
Total: 6 bytes  |  Pipe 0: E7:E7:E7:E7:E7  |  2 Mbps DPL
```

## Patterns

| # | Name              | Description                                      |
|---|-------------------|--------------------------------------------------|
| 0 | rainbow_wipe      | Full-wheel rainbow slides across groups          |
| 1 | christmas_string  | Festive palette with per-group breathing         |
| 2 | christmas_static  | Static green tree with yellow star               |
| 3 | christmas_chase   | Rolling festive palette, shifts every 250 ms     |
| 4 | group_cascade     | Groups light up in sequence (8 s cycle)          |
| 5 | y_fall            | Colour waterfall top → bottom (3 s)              |
| 6 | y_rise            | Colour waterfall bottom → top (3 s)              |
| 7 | x_sway            | Sine wave sweeps horizontally, green             |
| 8 | star_pulse        | Star pulses warm white; tree breathes green      |
| 9 | twinkle           | Deterministic sparkle (Knuth hash of tick)       |
|10 | snow_drop         | Snowflakes fall from star to base                |
|11 | heartbeat         | Double-beat red pulse (1 s period)               |
|12 | radial_from_star  | Gaussian rings expand from star (2.5 s)          |
|13 | off               | All LEDs off                                     |

Button (P0.19 on master) cycles 0→1→…→13→0.

## sdk_config.h note

`NRF_LOG_BACKEND_UART_ENABLED` **must be 0** in both master and slave
`sdk_config.h` files.  The nRF5 SDK UART backend driver claims P0.06, which is the
WS2812B DIN line on both boards.  RTT (SEGGER J-Link) is used for logging instead.
