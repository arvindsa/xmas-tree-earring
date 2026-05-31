# Slave Firmware — Christmas-tree Ear-ring

nRF52840 DK (PCA10056) or nRF52832 DK (PCA10040) acting as the ESB Primary Receiver.

## What it does

- Receives a **6-byte state frame** from the master every ~33 ms.
  - Frame: `[seq(1)] [pat_idx(1)] [tick_ms(4 LE)]`
- **Renders the same pattern locally** using the shared deterministic pattern library — no pixel data crosses the radio link.
- Uses a **DWT cycle-counter timer** to extrapolate the master's `tick_ms` between received packets, keeping animation smooth even during radio gaps.
- Drives a local 12-LED WS2812B strip on P0.06 at ~30 Hz.

## Pin assignments

| Pin   | Function         |
|-------|------------------|
| P0.06 | WS2812B DIN (PWM0) |

## Build

```bash
export NRF5_SDK_PATH=/path/to/nRF5_SDK_17.1.0_ddde560
# nRF52840 DK:
cd pca10056/blank/armgcc && make
# nRF52832 DK:
cd pca10040/blank/armgcc && make
```

Flash (nRF52840):
```bash
make flash
make flash_snr SNR=1050202145   # J-Link serial for the nRF52840 DK
```

## Source layout

```
slave/
├── src/
│   ├── main.c          — boot, ESB PRX, DWT extrapolation, render loop
│   ├── dwt_timer.h/c   — Cortex-M4 DWT cycle-counter ms timer
├── pca10040/blank/     — nRF52832 DK build (Makefile, linker, sdk_config)
└── pca10056/blank/     — nRF52840 DK build (Makefile, linker, sdk_config)
```

Shared code lives in `../shared/` (ws2812b, led_layout, patterns, esb_protocol).

## DWT extrapolation

The slave captures `DWT->CYCCNT` each time it receives a packet, then estimates the master's tick between packets as:

```
tick = anchor_ms + (DWT->CYCCNT - anchor_cyc) / 64000
```

This keeps animation smooth during radio gaps. The 67-second wrap period of CYCCNT is handled safely by unsigned subtraction.
