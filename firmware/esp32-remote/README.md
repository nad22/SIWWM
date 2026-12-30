# SIWWM ESP32 Remote Firmware

PlatformIO project for the `VCR_REMOTE` Bluetooth remote: 14 buttons, a rotary encoder, and a two-color status LED on an ESP32 DevKit.

```bash
pip install platformio
cd firmware/esp32-remote
pio run -e esp32dev -t upload      # build and flash over USB
pio device monitor -b 115200       # serial log
```

- `include/config.h`: pins, timing, encoder steps, Bluetooth name
- `src/main.cpp`: firmware

Wiring, protocol, pairing, and troubleshooting: [docs/60-esp32-remote.md](../../docs/60-esp32-remote.md)
