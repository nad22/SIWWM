# Installation

## Requirements

- Raspberry Pi 4
- Raspberry Pi OS Lite 64-bit (Trixie)
- SSD or microSD card with at least 4 GB
- Network access
- A power supply that is strong enough for the Pi and the attached hardware

Wire the hardware first: see [Hardware](docs/10-hardware.md), [Wiring](docs/50-wiring.md), and [Servos](docs/40-servos.md). You can also install without any VCR hardware and add it later.

## Prepare the Pi

1. Write Raspberry Pi OS Lite 64-bit with Raspberry Pi Imager. Set the hostname, user, network, and SSH there.
2. Start the Pi and connect by SSH.

## Install SIWWM

```bash
bash <(curl -fsSL https://github.com/nad22/SIWWM/releases/latest/download/install.sh)
```

The installer asks whether SIWWM should start at boot, and as which user. Answer `y` for a VCR that turns on ready to use. Then reboot:

```bash
sudo reboot
```

Without autostart, start SIWWM with `siwwm` on the Pi's own console.

To install a certain version, add its tag at the end of the command, for example `v1.0.133`.

### What the Installer Changes

- Installs packages, including mpv, Qt 6, BlueZ, and Python 3
- Installs SIWWM to `/opt/siwwm` and the command `siwwm`
- Installs [Zaparoo Core](https://zaparoo.org/) for the NFC reader, as a service of the SIWWM user
- Replaces the SIWWM hardware block in `/boot/firmware/config.txt` (see below)
- Shows a test card while the Pi starts
- Adds udev rules for the servos and the display, and sudo rules for the SIWWM user: shut down, restart, open a terminal, change the display mode, and prepare the servo outputs
- With autostart: adds the service `siwwm` and turns off the login prompt on the screen

### Hardware Block in config.txt

```ini
[all]
dtparam=i2c_arm=on
dtoverlay=hifiberry-dac
dtoverlay=i2s-mmap
dtoverlay=pwm-2chan,pin=12,func=4,pin2=13,func2=4
gpio=4=op,dh
dtoverlay=gpio-poweroff,gpiopin=4,active_low=1
dtoverlay=gpio-shutdown,gpio_pin=11,active_low=1,gpio_pull=up,debounce=100
dtparam=audio=off
```

This turns on the OLED (I2C), the amplifier (I2S), the servos (PWM), and the power latch. It turns off the Pi's analog audio. [config/config.txt.example](config/config.txt.example) is a complete example.

For a CRT on composite video, add the TV-out settings for your standard (PAL or NTSC). The 240-MP wiki has [tested setups](https://github.com/anthonycaccese/240-MP/wiki/Hardware-Testing). If circles look like eggs during playback, set `monitorpixelaspect` in `~/.config/mpv/mpv.conf`. For NTSC, `0.888889` is a good start.

## After the Installation

1. Copy videos to `~/.local/share/SIWWM/media`, or choose another folder in **Settings > Local Tapes > Media Directory**.
2. Pair the remote in **Settings > ESP32 Remote**. See [Remote](docs/60-esp32-remote.md#pairing).
3. Set the time in **Settings > Clock**.
4. Turn on the modules you want in **Settings**. See [Modules](docs/30-modules.md).

The [User Guide](docs/00-user-guide.md) explains the rest.

## Update

Use **Settings > Update**, or run the installer again. Your settings are kept. Answer `y` to the autostart question again if you use autostart.

A release that changes the installer itself, for example with a new package, needs the installer.

The remote has its own firmware and is not updated with SIWWM. See [Firmware Build](docs/60-esp32-remote.md#firmware-build).

## Files

| Path | Contents |
| --- | --- |
| `~/.local/share/SIWWM/config.json` | settings |
| `~/.local/share/SIWWM/vcr-hardware.json` | hardware settings, created when you first change one |
| `~/.local/share/SIWWM/media`, `tv`, `ambient` | default video folders |
| `~/.config/zaparoo/config.toml` | NFC settings |
| `/opt/siwwm` | the program |

## Troubleshooting

Look at the log first:

```bash
sudo journalctl -u siwwm -b       # since the last start
sudo journalctl -u siwwm -f       # live
```

| Problem | Check |
| --- | --- |
| SIWWM does not start | the log, and `systemctl status siwwm` |
| No picture | display settings in `config.txt`, HDMI or composite cable |
| OLED stays dark | `ls /dev/i2c-1`, wiring, address `0x3C` with `i2cdetect -y 1` |
| Buttons do nothing | pins in `vcr-hardware.json`; each button connects its pin to ground |
| Tape motor does not move | `cat /sys/class/pwm/pwmchip0/npwm` must show 2 or more; servo power |
| No VCR sounds | `aplay -l` must list `sndrpihifiberry`; volume in **Settings > VCR Hardware** |
| Remote not found | see [Remote](docs/60-esp32-remote.md#status-and-troubleshooting) |
| NFC tags are ignored | `systemctl --user status zaparoo` |
| TV mode shows no channels | see [TV Mode](docs/70-tv-simulator.md#troubleshooting) |
| Pi does not stay on | see [Power Latch](docs/50-wiring.md#power-latch) |

## Uninstall

```bash
sudo systemctl disable --now siwwm
sudo systemctl unmask getty@tty1.service autovt@.service
sudo rm -rf /opt/siwwm
sudo rm -f /usr/local/bin/siwwm /usr/local/libexec/siwwm-*
sudo rm -f /etc/systemd/system/siwwm.service /etc/systemd/system/siwwm-terminal.service
sudo rm -f /etc/sudoers.d/siwwm-* /etc/udev/rules.d/99-siwwm-*
sudo systemctl daemon-reload
```

The `unmask` line brings back the login prompt on the screen. Your settings and videos stay in `~/.local/share/SIWWM`. Zaparoo, the boot screen, and the block in `config.txt` also stay. Keep `gpio=4=op,dh` and the two lines after it as long as the power latch is connected.

## Other Systems

SIWWM releases are for the Raspberry Pi 4 only. For development, you can build it on macOS and desktop Linux: see [Building](BUILDING.md). For everyday use there, take [240-MP](https://github.com/anthonycaccese/240-MP).
