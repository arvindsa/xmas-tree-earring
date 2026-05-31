# Master Firmware — Christmas-tree Ear-ring

nRF52832 DK (PCA10040) acting as the ESB Primary Transmitter.

## What it does

- Runs one of **14 group-wise LED animation patterns** on a local 12-LED WS2812B strip via PWM.
- A **push-button (P0.19)** cycles through patterns (wraps: 0→1→…→13→0).
- Broadcasts a **6-byte state frame** to the slave every ~33 ms over Enhanced ShockBurst (2 Mbps).
  - Frame: `[seq(1)] [pat_idx(1)] [tick_ms(4 LE)]`
  - The slave replicates the display locally — no pixel data crosses the radio link.

## Pin assignments

| Pin   | Function          |
|-------|-------------------|
| P0.06 | WS2812B DIN (PWM0)|
| P0.19 | Push-button (active-LOW, ext. pull-up) |

## Build

```bash
export NRF5_SDK_PATH=/path/to/nRF5_SDK_17.1.0_ddde560
cd pca10040/blank/armgcc
make
```

Flash:
```bash
make flash           # single DK connected
make flash_snr SNR=<J-Link serial>
```

## Source layout

```
master/
├── src/
│   ├── main.c      — boot, main loop, ESB PTX
│   ├── btn.h/c     — debounced push-button driver
└── pca10040/blank/
    ├── armgcc/     — Makefile, linker script
    └── config/     — sdk_config.h
```

Shared code lives in `../shared/` (ws2812b, led_layout, patterns, esb_protocol).

## Tuning

| Constant        | File          | Default | Effect                          |
|-----------------|---------------|---------|---------------------------------|
| `BRIGHTNESS_PCT`| `src/main.c`  | 10      | LED brightness (% of 255)       |
| `FRAME_MS`      | `src/main.c`  | 33      | Frame period (~30 Hz)           |
| `BTN_DEBOUNCE`  | `src/main.c`  | 2       | Debounce window (× FRAME_MS ms) |
