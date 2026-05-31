# Xmas Tree Earring

A pair of wireless, synchronized LED earrings with nRF52 MCUs running deterministic animation patterns.

## Hardware

- **PCB Design**: KiCad project files in `/pcb`
- **Components**: Custom PCBs with nRF52832 (master) and nRF52840 (slave), 12 WS2812B RGB LEDs each
- **Power**: Coin cell battery per earring

## Firmware

- **Master**: nRF52832-based control unit with button for pattern selection
- **Slave**: nRF52840-based synchronized unit that mirrors the master's animation

Both units communicate via Nordic ESB (Enhanced ShockBurst) radio protocol to keep animations frame-perfect synchronized.

## Building

Firmware builds require the nRF5 SDK and ARM GCC toolchain. See `/firmware/README.md` for details.

## Design Documentation

- Sync mechanism and architecture: See firmware `ARCHITECTURE.md` files
- Development log with debugging notes and design decisions in root `DEVLOG.md`
