# SIWWM Project Overview

SIWWM is a Raspberry Pi 4 VCR-style media appliance based on 240-MP. It combines Qt 6/QML navigation, mpv playback, physical GPIO controls, an SSD1309 OLED, load/eject servos, I2S sound effects, NFC playback handoff, an ESP32 Bluetooth remote, and a P-MOSFET/NPN power latch.

Kodi and LibreELEC are not used. SIWWM runs on Raspberry Pi OS Lite 64-bit and launches mpv as a separate process.

## System Layers

```text
Physical controls / ESP32 / NFC
            |
            v
VcrHardwareController / NFC backend
            |
            v
SIWWM 240-MP Qt 6/QML application
            |
            v
MpvController
            |
            v
mpv + DRM/VT display handoff
```

## Operating Modes

- **Module browser:** 240-MP modules are discovered from `modules/*/manifest.json`.
- **Media playback:** SIWWM hands the display and playback process to mpv.
- **TV mode:** the TV simulator plays live channels with a programme guide, built from the TV folder, Jellyfin, or Plex.
- **Load/eject:** GPIO and PWM hardware sequences operate the cassette mechanism.
- **Standby/shutdown:** GPIO11 requests shutdown and GPIO4 releases the hardware latch after power-off.

## SIWWM Hardware

- Raspberry Pi 4
- SSD1309 128x64 OLED over I2C
- Direct GPIO transport, reset, load, endstop, and reserve buttons
- Servo1 and Servo2 through hardware PWM
- MAX98357A-compatible I2S amplifier
- PN532 USB or PC/SC NFC reader
- ESP32 `VCR_REMOTE` Bluetooth remote
- P-MOSFET/NPN power latch

## Ownership Boundaries

- 240-MP owns modules, navigation, settings, and media browsing.
- SIWWM owns physical hardware integration and Raspberry Pi policies.
- mpv owns decoding and playback after the handoff.
- Linux GPIO and PWM interfaces own direct hardware I/O.
- `gpio-poweroff` and `gpio-shutdown` own kernel-level power-button behavior.

## Documentation

- [Hardware Parts](10-hardware.md)
- [Software Architecture](20-software-architecture.md)
- [Raspberry Pi Installation](30-installation.md)
- [Wiring and Commissioning](50-wiring.md)
- [Servo Configuration](40-servos.md)
- [ESP32 Remote](60-esp32-remote.md)
- [Developer Architecture](../ARCHITECTURE.md)
- [Build and Run](../BUILDING.md)
- [End-User Installation](../INSTALL.md)
