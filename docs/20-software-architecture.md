# SIWWM Software Architecture

## Runtime Stack

```text
QML application shell
        |
Module discovery and routing
        |
VcrHardwareController  <->  GPIO / PWM / OLED / Bluetooth
        |
MpvController
        |
mpv process
```

## 240-MP Base

SIWWM retains the upstream 240-MP module system:

- Modules are discovered from `modules/*/manifest.json`.
- Views use `Root.qml` and `FocusScope` navigation patterns.
- C++ backends register through `AppCore` and `src/main.cpp`.
- mpv is launched for playback rather than linked into the application.
- User configuration is stored in the application data directory.

Read [ARCHITECTURE.md](../ARCHITECTURE.md) for module anatomy and navigation contracts.

## SIWWM Hardware Controller

`src/hardware/VcrHardwareController.cpp` owns:

- GPIO polling and debounce
- Load-switch and load-endstop state
- OLED status rendering
- Servo PWM sequences
- Servo safety limits
- I2S sound effects, and synthesized game sounds (`src/audio/RetroSound`, notes in `modules/games/views/Sounds.js`)
- ESP32 Bluetooth RFCOMM input
- Hardware action and release signals

Configuration is loaded from `config/vcr-hardware.json`.

## GPIO Actions

The controller maps direct GPIO pins to action names:

- `PLAY_PAUSE`, `STOP`, `FF`, `RW`, `NEXT`, `PREV`, `GO_START`
- `EJECT`, `LOAD`, `LOAD_STOP`, `RESET`
- Reserve inputs: `UP`, `DOWN`, `BACK`
- `TIME_TOGGLE`: switches the OLED between clock and tape counter; ignored in TV mode, which always shows the clock

GPIO4 and GPIO11 are excluded from ordinary button initialization. GPIO18/19/21 are protected from accidental I2S GPIO reuse. GPIO20 is only the I2S capture input, which the DAC does not use, so it carries the clock/counter button.

On a Pi 4 or older the levels are read from the GPIO registers (`/dev/gpiomem`). Elsewhere the controller falls back to sysfs and `gpioget`.

## Display Handoff

On a headless Raspberry Pi session, `MpvController` switches the VT, drops DRM master, and hands the display to mpv.

## TV Mode

`TvBackend` runs the [TV simulator](70-tv-simulator.md) from `third_party/tv-simulator`. `MpvController` starts one idle mpv that stays open until TV mode ends. `TvBackend` then starts `python3 -m tvsim.player.mpv_tv` with mpv's IPC socket. The simulator tells mpv what to play, draws the banner and the guide as mpv overlays, and binds the keys. It reports the channel with `script-message tvsim-channel`, which reaches the OLED through `MpvController::tvChannelChanged`.

The simulator is GPL-2.0 only and SIWWM is GPL-3.0, so it must stay a separate process. Do not copy its code into `src/` or `modules/`, and do not link the two.

## Servo Safety

Servo1 uses a continuously running safety monitor that can stop the motor on:

- load switch release
- endstop activation
- GPIO read failure
- maximum run-time expiry
- application shutdown

Servo2 is a position servo opened/closed with smooth or direct pulse updates according to configuration.

## NFC and Bluetooth

NFC cards route through the NFC module and can hand off to another module. Bluetooth remote commands arrive as text events and are normalized by the input manager.

`ZaparooLibrary` keeps Zaparoo Core's media database in step with SIWWM. It writes `~/.local/share/zaparoo/launchers/SIWWM.toml` from the media folders set for Local Tapes, TV and Ambient Mode, then requests a scan of the `Video` system. It does so at startup, when one of these folders is changed, and about 30 seconds after files were added or removed. Scans wait until no video is playing. Do not edit `SIWWM.toml`; it is overwritten.

## Configuration Files

- `config/vcr-hardware.json`: runtime hardware map
- `firmware/esp32-remote/include/config.h`: remote pins, timing, and encoder steps (needs reflashing)
- `config/config.txt.example`: Raspberry Pi firmware configuration template
- `/boot/firmware/config.txt`: active Pi firmware configuration
- Application data directory: module settings and runtime state

## Developer References

- [ARCHITECTURE.md](../ARCHITECTURE.md)
- [BUILDING.md](../BUILDING.md)
- [CONTRIBUTING.md](../CONTRIBUTING.md)
