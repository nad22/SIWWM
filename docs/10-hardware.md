# Hardware Parts

## Required Hardware

- Raspberry Pi 4
- 5 V power supply with sufficient current for the Pi and peripherals
- Raspberry Pi OS Lite 64-bit storage media
- SSD1309 128x64 OLED
- Momentary buttons for transport and system actions
- Load/eject servos or mechanical actuators
- Common ground between the Pi, latch, buttons, OLED, amplifier, and servos

## GPIO Reference

| Function | BCM GPIO | Physical Pin |
| --- | ---: | ---: |
| Play/Pause | 27 | 13 |
| Stop | 17 | 11 |
| Fast Forward | 23 | 16 |
| Rewind | 22 | 15 |
| Next | 25 | 22 |
| Previous | 24 | 18 |
| Go Start | 26 | 37 |
| Eject | 5 | 29 |
| Load | 6 | 31 |
| Load endstop | 0 | 27 |
| Reset/UI-TV | 16 | 36 |
| Reserve1 | 10 | 19 |
| Reserve2 | 7 | 26 |
| Reserve3 | 8 | 24 |

Buttons are active-low and use internal pulls. The Eject debounce is 80 ms, the load endstop debounce is 30 ms, and other buttons use 50 ms.

GPIO0 is only suitable for the load endstop if no HAT EEPROM or alternate HAT function occupies pins 27/28.

## Reserved GPIO

| GPIO | Purpose | Do not claim as a button |
| --- | --- | --- |
| 4 | Latch hold output | Yes |
| 11 | Shutdown input | Yes |
| 12 | Servo1/PWM channel configuration | Yes |
| 13 | Servo2/PWM channel configuration | Yes |
| 18 | I2S BCLK | Yes |
| 19 | I2S LRCLK/LRC | Yes |
| 20 | Reserved/protected I2S-adjacent GPIO | Yes |
| 21 | I2S DIN | Yes |

## OLED

The default SSD1309 configuration is:

- Bus: 1
- Address: `0x3C`
- Brightness: 207
- Dim brightness: 8
- Dim timeout: 0/off
- Pixel shift: 1 px
- Clock seconds: enabled
- Clock colon blink: enabled

OLED connections:

| OLED Pin | Raspberry Pi |
| --- | --- |
| VCC | 3.3 V, pin 1 |
| GND | Ground, pin 6 |
| SDA | GPIO2, pin 3 |
| SCL | GPIO3, pin 5 |

## I2S Amplifier

The project installer enables HiFiBerry DAC/I2S and disables onboard analog audio. A MAX98357A-compatible amplifier normally uses:

| Amplifier Pin | Raspberry Pi |
| --- | --- |
| VIN | 5 V, pin 2 or 4 |
| GND | Ground |
| BCLK | GPIO18, pin 12 |
| LRC | GPIO19, pin 35 |
| DIN | GPIO21, pin 40 |

Leave amplifier mode pins according to the amplifier module's hardware configuration.

## NFC

- PN532 USB: recommended, no daemon dependency
- PC/SC readers such as ACR122U: optional `libpcsclite` and `pcscd`

Run `scripts/setup-nfc-reader.sh` for reader permissions and PC/SC setup.

## ESP32 Remote

The Bluetooth remote uses the device name `VCR_REMOTE` and RFCOMM channel 1. See [ESP32 Remote](60-esp32-remote.md) for parts, wiring, and firmware.

## Power Latch Parts

- Q1: logic-level P-channel MOSFET, for example NDP6020P or FQP27P06
- Q2: BC547 or 2N3904 NPN transistor
- D1: 1N5819 Schottky diode
- R1: 10 kOhm
- R2: 1 kOhm
- R4: 10 kOhm
- SW1: normally-open power button
- R3: not installed
