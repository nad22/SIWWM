# Software Overview

SIWWM is 240-MP plus the VCR hardware, TV mode, and games. This page describes the parts that SIWWM adds. Modules, settings, views, and playback are described in [Architecture](../ARCHITECTURE.md).

## How the Parts Work Together

```mermaid
flowchart TD
    panel["Front panel, switches"] --> vcr["VcrHardwareController"]
    remote["ESP32 remote"] -- Bluetooth --> vcr
    vcr --> out["OLED, servos, sounds"]
    vcr --> main["main.cpp: routes actions"]
    tag["NFC tag"] --> zap["Zaparoo Core"] -- "siwwm --play-media" --> main
    main --> input["InputManager"] --> qml["QML views"]
    main --> mpvc["MpvController"]
    qml --> mpvc
    mpvc -- "IPC socket" --> mpv["mpv"]
    tv["TV simulator (Python)"] -- "IPC socket" --> mpv
```

mpv, Zaparoo Core, and the TV simulator are separate programs. SIWWM starts mpv and the simulator; systemd starts Zaparoo.

| Part | Where |
| --- | --- |
| GPIO, OLED, servos, sounds, Bluetooth | `src/hardware/VcrHardwareController` |
| Game sounds | `src/audio/RetroSound`, notes in `modules/games/views/Sounds.js` |
| Routing of button actions | `src/main.cpp` |
| Zaparoo media folders | `src/util/ZaparooLibrary` |
| TV mode | `src/modules/tv`, `modules/tv`, `third_party/tv-simulator` |
| Games | `modules/games` |
| Spooling, PLAY and FF display in the player | `scripts/mpv-shuttle.lua`, `scripts/mpv-media-keys.lua` |
| Remote firmware | `firmware/esp32-remote` |
| Hardware settings | `config/vcr-hardware.json` |

## Actions

Every button becomes a named action, whether it is on the front panel or on the remote:

- `PLAY_PAUSE`, `STOP`, `FF`, `RW`, `NEXT`, `PREV`, `GO_START`
- `UP`, `DOWN`, `LEFT`, `RIGHT`, `SELECT`, `BACK`
- `LOAD`, `LOAD_STOP`, `EJECT`, `RESET` (the TV button), `TIME_TOGGLE` (the CLOCK button)

`main.cpp` sends transport actions to `MpvController` and the others to `InputManager`, which turns them into key events for the QML views. In TV mode, transport actions go to the TV simulator as keys.

## GPIO

On a Pi 4 or older, the controller reads all levels from the GPIO registers (`/dev/gpiomem`). Elsewhere it falls back to sysfs and `gpioget`. Buttons and the servo safety monitor must read the same source.

It never uses GPIO4 and GPIO11 (power latch) or GPIO18, 19, and 21 (amplifier) as buttons. GPIO20 is free because the amplifier has no capture input.

## Servo Safety

Servo 1 runs under a monitor of its own. It stops the motor when the LOAD switch opens, the end switch closes during loading, a pin cannot be read, the time limit is reached, or SIWWM ends. See [Servos](40-servos.md).

## Display Handoff

Without a desktop, only one program can draw on the screen. Before playback, `DisplayHandoff` hands the screen to mpv, and takes it back afterwards. See [Architecture](../ARCHITECTURE.md#raspberry-pi-headless-hand-off-eglfs).

## TV Mode

`MpvController` starts one idle mpv that stays open until TV mode ends. `TvBackend` then starts `python3 -m tvsim.player.mpv_tv` from `third_party/tv-simulator` with mpv's IPC socket. The simulator tells mpv what to play, draws the banner and the guide as mpv overlays, and binds the keys. It reports the channel with `script-message tvsim-channel`, which reaches the OLED through `MpvController::tvChannelChanged`.

The simulator is GPL-2.0 only and SIWWM is GPL-3.0, so it must stay a separate process. Do not copy its code into `src/` or `modules/`, and do not link the two.

`third_party/tv-simulator` is a git subtree of [nad22/MiSTer-TV-Simulator](https://github.com/nad22/MiSTer-TV-Simulator), branch `siwwm`. Make changes there first. [SIWWM.md](../third_party/tv-simulator/SIWWM.md) explains how to bring them here.

## NFC

Zaparoo Core reads the tags and runs `siwwm --play-media <file>`. That process only passes the path to the running SIWWM through a local socket (`siwwm-zaparoo`) and ends. Taking the cassette out runs `siwwm --stop-media`.

`ZaparooLibrary` writes `~/.local/share/zaparoo/launchers/SIWWM.toml` from the folders of Local Tapes, TV, and Ambient Mode, then asks Zaparoo to scan its `Video` system. It does so at startup, when one of these folders is changed, and about 30 seconds after files were added or removed. Scans wait until no video is playing. Do not edit `SIWWM.toml`; it is overwritten.

## Remote

SIWWM opens the RFCOMM connection itself and keeps it open. It switches the remote to raw mode, so that scaling and long presses happen in SIWWM. The protocol is in [Remote](60-esp32-remote.md#commands).
