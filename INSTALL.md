# SIWWM Installation

SIWWM combines the 240-MP media application with Raspberry Pi VCR hardware: GPIO controls, an SSD1309 OLED, servos, I2S audio, NFC readers, an ESP32 Bluetooth remote, and a hardware power latch.

See [Hardware Parts](docs/10-hardware.md), [Wiring and Commissioning](docs/50-wiring.md), [Servo Configuration](docs/40-servos.md), and [ESP32 Remote](docs/60-esp32-remote.md) before wiring hardware.

## Supported Raspberry Pi Setup

- Raspberry Pi 4
- Raspberry Pi OS Lite 64-bit
- SSD or microSD storage
- SSH access and network connectivity
- Power supply sufficient for the Pi and attached hardware

SIWWM does not require Kodi or LibreELEC.

## Prepare Raspberry Pi OS

1. Write Raspberry Pi OS Lite 64-bit with Raspberry Pi Imager.
2. Configure hostname, user, network, and SSH during image customization.
3. Boot the Pi and connect by SSH.
4. Run `sudo raspi-config`.
5. Enable auto-login if SIWWM should start at boot.
6. Expand storage and reboot.

## Install SIWWM

```bash
bash <(curl -fsSL https://github.com/nad22/SIWWM/releases/latest/download/install.sh)
```

The installer installs dependencies, installs the SIWWM release, configures hardware overlays, and optionally creates a systemd autostart service.

After installation:

```bash
siwwm
```

For autostart logs:

```bash
sudo journalctl -u siwwm -f
```

## Hardware Configuration

Runtime hardware settings are in `config/vcr-hardware.json`:

- `buttons`: GPIO names and pin assignments
- `display`: SSD1309 bus, address, brightness, and clock layout
- `servos`: PWM channels and pulse/angle values
- `sounds`: I2S sound device
- `remote`: ESP32 Bluetooth name and RFCOMM channel

Do not put GPIO4 or GPIO11 in the button map. GPIO18/19/21 are reserved for I2S. GPIO12/13 are reserved for servo PWM.

## Raspberry Pi Firmware Configuration

The SIWWM installer normalizes `/boot/firmware/config.txt` or `/boot/config.txt` to one consolidated hardware block:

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

GPIO4 is the latch hold/output and GPIO11 is the shutdown input. GPIO10 remains Reserve1 and is not a latch pin.

Reboot after installation:

```bash
sudo reboot
```

## Display and Audio

Verify I2C:

```bash
ls -l /dev/i2c-1
```

Verify PWM:

```bash
cat /sys/class/pwm/pwmchip0/npwm
```

Verify ALSA cards:

```bash
aplay -l
cat /proc/asound/cards
```

For an I2S amplifier, the default SIWWM sound device is:

```text
plughw:CARD=sndrpihifiberry,DEV=0
```

For CRT composite output, use the appropriate Raspberry Pi TV-out `config.txt` settings. `monitorpixelaspect` in an mpv configuration can compensate for NTSC/PAL pixel aspect ratios. A starting value is `0.888889`, adjusted after testing with a 4:3 pattern.

## NFC Reader

For PN532 or PC/SC readers:

```bash
bash scripts/setup-nfc-reader.sh
```

PN532 USB needs no libpcsc daemon. PC/SC readers such as ACR122U require `pcscd` and `libpcsclite`.

## ESP32 Remote

Pair and trust `VCR_REMOTE`:

```bash
sudo bluetoothctl
agent on
scan on
trust <MAC_ADDRESS>
pair <MAC_ADDRESS>
```

Or pair it in **Settings > ESP32 Remote**. SIWWM then connects by itself. To build and flash the remote's firmware, see [ESP32 Remote](docs/60-esp32-remote.md#firmware-build).

Inspect controller logs:

```bash
sudo journalctl -u siwwm -f
```

## Updates

Use **Settings > Update** in SIWWM, or rerun the installer:

```bash
bash <(curl -fsSL https://github.com/nad22/SIWWM/releases/latest/download/install.sh)
```

Existing application settings are retained. If autostart is already installed, answer `Y` when the installer asks to install or refresh the systemd service.

## macOS ARM

For development or a desktop build:

```bash
brew install cmake qt@6 mpv sdl2
cmake -B build -DCMAKE_PREFIX_PATH=/path/to/Qt/6.x/macos .
cmake --build build
APP_ROOT=$(pwd) ./build/240mp.app/Contents/MacOS/240mp
```

macOS does not initialize the Raspberry Pi GPIO, PWM, OLED, latch, or I2S hardware. It is suitable for application and module development.

## Linux Desktop / SteamOS

Follow [BUILDING.md](BUILDING.md) for x86_64 AppImage and desktop build instructions. Hardware-specific GPIO documentation in this repository applies only to a Raspberry Pi installation.

## Exit and Power Controls

- The `RESET` button switches between UI and TV mode according to the active app navigation state.
- GPIO11 requests a clean OS shutdown.
- GPIO4 is released by `gpio-poweroff` when shutdown is complete.
- Reboot and Exit-to-Terminal options require the systemd service and are described in the application quit dialog.

## Uninstall

```bash
sudo rm -rf /opt/siwwm
sudo rm -f /usr/local/bin/siwwm
sudo systemctl disable --now siwwm.service
sudo rm -f /etc/systemd/system/siwwm.service /usr/local/bin/siwwm-stop
sudo systemctl daemon-reload
```

## Troubleshooting

- **OLED blank:** verify I2C, bus 1, address `0x3C`, and `/dev/i2c-1`.
- **Buttons missing:** verify `gpioget`, BCM pin assignments, pull-ups, and GPIO reservations.
- **Servo unavailable:** verify `pwm-2chan`, `/sys/class/pwm/pwmchip0`, and servo power.
- **NFC not detected:** rerun the reader setup and check permissions or `pcscd`.
- **Bluetooth remote missing:** pair and trust `VCR_REMOTE` in `bluetoothctl`.
- **Latch does not hold:** verify GPIO4 immediately rises, Q2 conduction, Q1 gate, common ground, supply voltage, D1 orientation, and absence of R3.
- **No application at boot:** inspect `sudo journalctl -u siwwm -b` and verify auto-login/service configuration.
