# SIWWM

**Sinnlos im Weltall Watching Machine**: a small 3D-printed VCR that plays your videos. It has working buttons, a motorized tape slot, a green display, and a remote control with a jog wheel.

![The SIWWM video recorder with a cassette on top](docs/images/siwwm.jpg)

Inside is a Raspberry Pi 4 that runs SIWWM, a fork of [240-MP](https://github.com/anthonycaccese/240-MP). Put in a cassette and the film on its NFC tag starts. Press STOP and the tape stays loaded. Switch to TV and you zap through live channels with a programme guide. In between, there are four games to play with the jog wheel.

| The remote | A cassette |
| --- | --- |
| ![Remote control with colored buttons and a jog wheel](docs/images/remote.jpg) | ![3D-printed cassette with a handwritten label](docs/images/cassette.jpg) |

## Built on Two Great Projects

SIWWM would not exist without these two projects. Thank you for building them, and for sharing them as free software!

- **[240-MP](https://github.com/anthonycaccese/240-MP)** by Anthony Caccese and its contributors: the VCR-style media player this project is a fork of. The menus, the modules for local files, Plex, Jellyfin, Emby, YouTube, and weather, and the handoff to mpv all come from there.
- **[MiSTer TV Simulator](https://github.com/killer1500nw/MiSTer-TV-Simulator)** by killer1500nw: 90s television with channels, schedules, ads, and a programme guide. It was written for the MiSTer FPGA. SIWWM's TV mode is a port of it, kept in the fork [nad22/MiSTer-TV-Simulator](https://github.com/nad22/MiSTer-TV-Simulator/tree/siwwm).

If you like SIWWM, please give them a star too. Without the VCR hardware, 240-MP itself is the better choice: it also runs on other Raspberry Pi models, macOS, and SteamOS.

## Screenshots

### Video Player

| Main menu | Local tapes |
| --- | --- |
| ![Main menu](docs/images/menu.png) | ![List of local tapes](docs/images/local-tapes.png) |
| **On-screen menu** | **Fast forward** |
| ![Player with progress bar, audio, and crop buttons](docs/images/player.jpg) | ![Picture during fast forward at 30x](docs/images/player-ff.jpg) |

### TV Mode

| Channel banner | Programme guide |
| --- | --- |
| ![Channel banner over the running programme](docs/images/tv-banner.jpg) | ![Programme guide with six channels](docs/images/tv-guide.png) |
| **Another look of the guide** | **Changing the channel** |
| ![Programme guide with the current and next programme](docs/images/tv-guide-modern.jpg) | ![Static while the channel changes](docs/images/tv-static.jpg) |

### Games

| Pong | Tape Breaker |
| --- | --- |
| ![Pong](docs/images/game-pong.png) | ![Tape Breaker](docs/images/game-tape-breaker.png) |
| **Static Storm** | **Tape Drift** |
| ![Static Storm](docs/images/game-static-storm.png) | ![Tape Drift](docs/images/game-tape-drift.png) |

## Features

- **A real front panel:** buttons for play, stop, rewind, fast forward, and skip, a motorized tape slot with a door, and VCR sounds from a built-in speaker.
- **OLED display** with clock, tape counter, and the name of the tape or TV channel.
- **Bluetooth remote** with an ESP32. The jog wheel seeks in videos, scrolls lists, changes channels, and moves the paddle in games.
- **Cassettes with NFC tags** that start a film, through [Zaparoo Core](https://zaparoo.org/).
- **Videos** from local folders, Plex, Jellyfin, Emby, and YouTube, with VCR-style spooling and optional deinterlacing.
- **TV mode** with live channels built from your own videos, a programme guide, and ads in the breaks.
- **Games:** Pong, Tape Breaker, Static Storm, and Tape Drift, with retro sounds.
- **Also included:** weather, ambient videos, and your own scripts.
- **Updates** from the settings menu.

## Hardware

- Raspberry Pi 4 with Raspberry Pi OS Lite 64-bit
- SSD1309 OLED, 128x64
- MAX98357A I2S amplifier with a speaker
- Two servos for the tape motor and the door
- NFC reader supported by Zaparoo, and NFC tags for the cassettes
- ESP32 DevKit, buttons, and a rotary encoder for the remote
- Push buttons, two switches in the tape slot, and a power latch circuit

The full parts list is in [Hardware](docs/10-hardware.md). All of these parts are optional for trying out the software: what is missing is skipped. Files for the 3D-printed case are not part of this repository.

## Installation

On a Raspberry Pi 4 with Raspberry Pi OS Lite 64-bit (Trixie):

```bash
bash <(curl -fsSL https://github.com/nad22/SIWWM/releases/latest/download/install.sh)
```

The installer changes the boot configuration of the Pi for the VCR hardware. Read the [installation guide](INSTALL.md) first.

## Documentation

| Document | Contents |
| --- | --- |
| [Installation](INSTALL.md) | Prepare the Pi, install, update, uninstall, troubleshooting |
| [User Guide](docs/00-user-guide.md) | Front panel, tapes, NFC cassettes, display, settings |
| [Hardware](docs/10-hardware.md) | Parts list and GPIO overview |
| [Wiring](docs/50-wiring.md) | Connections, power latch, and commissioning checklist |
| [Servos](docs/40-servos.md) | Calibration and the load and eject sequences |
| [Remote](docs/60-esp32-remote.md) | Build, flash, pair, and configure the ESP32 remote |
| [Modules](docs/30-modules.md) | Local Tapes, Plex, Jellyfin, Emby, YouTube, and more |
| [TV Mode](docs/70-tv-simulator.md) | Channels, programme guide, ads, and the channel editor |
| [Games](docs/80-games.md) | Controls, rules, and sound |

For developers:

| Document | Contents |
| --- | --- |
| [Software Overview](docs/20-software-architecture.md) | What SIWWM adds to 240-MP and how the parts work together |
| [Architecture](ARCHITECTURE.md) | Modules, settings, views, and playback in detail |
| [Building](BUILDING.md) | Build from source, debugging, and releases |
| [Contributing](CONTRIBUTING.md) | Guidelines for changes |
| [Security](SECURITY.md) | How to report a vulnerability |
| [Remote Firmware](firmware/esp32-remote/) | PlatformIO project for the ESP32 |

## Questions and Problems

Please open an [issue](https://github.com/nad22/SIWWM/issues/new/choose). Look at [Troubleshooting](INSTALL.md#troubleshooting) first.

## More Thanks

- [mpv](https://mpv.io/) plays all the videos.
- [Zaparoo Core](https://github.com/ZaparooProject/zaparoo-core) reads the NFC tags.
- Plex, Jellyfin, Emby, [Open-Meteo](https://open-meteo.com/), and the US National Weather Service provide open interfaces.
- [WeatherStar 3000+](https://github.com/netbymatt/ws3kp) by netbymatt inspired the weather module.
- The VCR OSD Mono font is by [Riciery Santos Leal (mrmanet)](https://www.dafont.com/vcr-osd-mono.font). [GNU Unifont](https://unifoundry.com/unifont/) fills in missing characters ([license](assets/fonts/LICENSE-unifont.txt)).
- The [Blender open movies](https://studio.blender.org/films/) in the screenshots are © Blender Foundation: Big Buck Bunny ([CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)) and Elephants Dream ([CC BY 2.5](https://creativecommons.org/licenses/by/2.5/)).
- Large parts of 240-MP and SIWWM were written with [Claude Code](https://claude.com/claude-code).

## License

SIWWM is licensed under the [GNU General Public License v3.0](LICENSE), like 240-MP.

The TV simulator in [third_party/tv-simulator](third_party/tv-simulator/) is a separate program under the [GNU General Public License v2.0](third_party/tv-simulator/LICENSE). [SIWWM.md](third_party/tv-simulator/SIWWM.md) lists what the port changed.

SIWWM is a hobby project. It is not affiliated with Plex, Jellyfin, Emby, YouTube, MiSTer, or the Blender Foundation.
