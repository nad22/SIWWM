# Raspberry Pi Installation

## Requirements

- Raspberry Pi 4
- Raspberry Pi OS Lite 64-bit
- 4 GB minimum storage, SSD or SD card
- Network access
- Optional OLED, GPIO controls, servos, NFC reader, and ESP32 remote

## Prepare Raspberry Pi OS

Write Raspberry Pi OS Lite 64-bit with Raspberry Pi Imager. Configure hostname, user, Wi-Fi, and SSH during customization.

Enable auto-login if SIWWM must start at boot:

```bash
sudo raspi-config
```

Select **System Options > Auto Login** and reboot.

## Configure the Pi

Use the project template from `config/config.txt.example` or merge its `[all]` block into `/boot/firmware/config.txt`.

The SIWWM installer normalizes `/boot/firmware/config.txt` or `/boot/config.txt` and removes duplicate/legacy hardware entries.

## Install SIWWM

```bash
bash <(curl -fsSL https://github.com/nad22/SIWWM/releases/latest/download/install.sh)
```

The installer installs dependencies, places the application, normalizes hardware overlays, and optionally creates a systemd service.

Inspect the service:

```bash
sudo systemctl status siwwm --no-pager
sudo journalctl -u siwwm -f
```

Start manually:

```bash
siwwm
```

## Hardware Configuration

Runtime hardware settings are loaded from `config/vcr-hardware.json`.

Verify:

```bash
ls -l /dev/i2c-1
cat /sys/class/pwm/pwmchip0/npwm
```

GPIO4 and GPIO11 must remain in `config.txt`, not in the button map. GPIO18/19/21 must remain reserved for I2S. GPIO12/13 are reserved for PWM.

## NFC Reader

PN532 USB and PC/SC readers are supported. Run:

```bash
bash scripts/setup-nfc-reader.sh
```

## ESP32 Remote

Pair `VCR_REMOTE`:

```bash
sudo bluetoothctl
agent on
scan on
trust <MAC_ADDRESS>
pair <MAC_ADDRESS>
```

Or pair it in **Settings > ESP32 Remote**. SIWWM then connects by itself. To build and flash the remote's firmware, see [ESP32 Remote](60-esp32-remote.md#firmware-build).

The remote name and RFCOMM channel are configured under `remote` in `config/vcr-hardware.json`.

## Update

Update from the application Settings > Update screen or rerun the installer:

```bash
bash <(curl -fsSL https://github.com/nad22/SIWWM/releases/latest/download/install.sh)
```

Existing application settings are retained.

## Uninstall

```bash
sudo rm -rf /opt/siwwm
sudo rm -f /usr/local/bin/siwwm
sudo systemctl disable --now siwwm.service
sudo rm -f /etc/systemd/system/siwwm.service /usr/local/bin/siwwm-stop
sudo systemctl daemon-reload
```

## Troubleshooting

- Blank display: verify display mode in `config.txt`, VT permissions, and systemd group membership.
- OLED absent: verify I2C, bus 1, address `0x3C`, and `/dev/i2c-1`.
- Buttons absent: verify `gpioget`, GPIO mapping, pull-ups, and reserved GPIO conflicts.
- PWM unavailable: verify `pwm-2chan`, `/sys/class/pwm`, channel exports, and servo power.
- No sound: verify I2S card detection and `sounds.device`.
- Remote absent: pair/trust `VCR_REMOTE` and check Bluetooth logs.
