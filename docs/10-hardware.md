# Hardware

![Front of the SIWWM](images/siwwm.jpg)

This page lists the parts and pins. [Wiring](50-wiring.md) shows how to connect them.

## Parts

| Part | Notes |
| --- | --- |
| Raspberry Pi 4 | with an SSD or microSD card |
| 5 V power supply | strong enough for the Pi, servos, and amplifier together |
| SSD1309 OLED, 128x64 | I2C version |
| MAX98357A amplifier and speaker | I2S |
| Servo 1, continuous rotation | tape motor |
| Servo 2, standard | door of the tape slot |
| Push buttons | front panel, all normally open |
| LOAD switch | closed while a cassette is in the slot |
| End switch | closes when the cassette is fully loaded |
| NFC reader | any reader that Zaparoo supports, for example a PN532 on USB |
| NFC tags | one for each cassette |
| Power latch | see below |
| Remote | see [Remote](60-esp32-remote.md#parts) |

Everything except the Pi is optional. SIWWM skips what it does not find.

### Power Latch

The latch turns the power on with a push button and cuts it after shutdown.

| Name | Part |
| --- | --- |
| Q1 | logic-level P-channel MOSFET, for example NDP6020P or FQP27P06 |
| Q2 | NPN transistor BC547 or 2N3904 |
| D1 | Schottky diode 1N5819 |
| R1, R4 | 10 kOhm |
| R2 | 1 kOhm |
| SW1 | push button, normally open |

## GPIO Overview

| GPIO | Pin | Use | Name in the configuration |
| ---: | ---: | --- | --- |
| 0 | 27 | End switch | `load_endstop` |
| 2, 3 | 3, 5 | OLED (SDA, SCL) | |
| 4 | 7 | Power latch, output | |
| 5 | 29 | EJECT | `eject` |
| 6 | 31 | LOAD switch | `load` |
| 7 | 26 | Down (reserve) | `reserve2` |
| 8 | 24 | Back (reserve) | `reserve3` |
| 10 | 19 | Up (reserve) | `reserve1` |
| 11 | 23 | POWER button, input | |
| 12 | 32 | Servo 2, door | |
| 13 | 33 | Servo 1, tape motor | |
| 16 | 36 | TV | `reset` |
| 17 | 11 | STOP | `stop` |
| 18, 19, 21 | 12, 35, 40 | Amplifier (BCLK, LRC, DIN) | |
| 20 | 38 | CLOCK | `time_toggle` |
| 22 | 15 | Rewind | `rw` |
| 23 | 16 | Fast forward | `ff` |
| 24 | 18 | − (skip back) | `prev` |
| 25 | 22 | + (skip forward) | `next` |
| 26 | 37 | Jump to the start (spare) | `go_start` |
| 27 | 13 | PLAY | `play_pause` |

Pins without a configuration name are fixed. Do not use them for buttons. GPIO0 only works without a HAT that has an EEPROM.

## Configuration

Most values are in **Settings > VCR Hardware**, **Clock**, and **ESP32 Remote**. SIWWM saves them in `~/.local/share/SIWWM/vcr-hardware.json`. To change a pin, edit that file and restart SIWWM. If it does not exist yet, start with a copy of the defaults:

```bash
cp /opt/siwwm/share/240mp/config/vcr-hardware.json ~/.local/share/SIWWM/
```

| Section | Contents |
| --- | --- |
| `buttons` | GPIO number of every button |
| `display` | OLED address, brightness, dimming, clock, and burn-in protection |
| `servos` | see [Servos](40-servos.md) |
| `sounds` | volume and sound device |
| `remote` | see [Remote](60-esp32-remote.md) |
