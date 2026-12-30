# ESP32 Bluetooth Remote

The ESP32 remote advertises as `VCR_REMOTE` and sends line-oriented commands over Bluetooth Serial/SPP/RFCOMM. Its firmware is part of this repository: [firmware/esp32-remote](../firmware/esp32-remote/).

## Hardware

- ESP32 DevKit (30 or 38 pins). It must be a classic ESP32: the S2, S3, and C3 have no Bluetooth Classic.
- Momentary push buttons, each between its GPIO and GND. The firmware enables the internal pull-ups, so no resistors are needed.
- Rotary encoder with A/B (quadrature) outputs
- Two-color status LED on GPIO2 and GPIO4. Set `LED_ACTIVE_HIGH` to 1 for common cathode or 0 for common anode.
- A stable 5 V supply of at least 1 A. Do not power the remote from the Raspberry Pi: when the voltage dips, the ESP32 drops out right after pairing.

### Encoder Wiring

| Encoder | ESP32 |
| --- | --- |
| A / CLK (white) | GPIO18 |
| B / DT (green) | GPIO23 |
| GND (black) | GND |
| VCC (red) | 3.3 V for a KY-040, 5 V for industrial encoders that need it |

Wire colors vary by vendor. Industrial encoders (for example 600 P/R with NPN open-collector outputs) may run from 5 V, but A and B must only be pulled up to 3.3 V. Add external 4.7 kOhm pull-ups to 3.3 V if the signal is unstable. Never feed 5 V into an ESP32 GPIO.

## Firmware Pin Map

| Function | ESP32 GPIO |
| --- | ---: |
| Encoder CLK | 18 |
| Encoder DT | 23 |
| Encoder switch | 5 |
| Play | 12 |
| Stop | 13 |
| Fast Forward | 14 |
| Rewind | 15 |
| Up | 16 |
| Down | 17 |
| Left | 19 |
| Right | 21 |
| OK | 27 |
| Back | 25 |
| Seek forward 10 seconds | 26 |
| Seek backward 10 seconds | 5 |
| Chapter next | 32 |
| Chapter previous | 33 |
| Status LED red | 2 |
| Status LED green | 4 |

GPIO5 is shared by the current seek-back and encoder-switch assignments. Do not enable both features without changing the firmware pin map.

## Commands

```text
PLAY
STOP
FF
RW
UP
DOWN
LEFT
RIGHT
OK
BACK
SEEK:+10
SEEK:-10
CHAPTER_NEXT
CHAPTER_PREV
```

Commands are CRLF-terminated. SIWWM maps supported commands through `VcrHardwareController` and `InputManager`.

## Encoder Raw Mode

A view that captures the encoder (Pong) switches the remote with a line sent to it:

```text
MODE:RAW     report encoder ticks since the last report as ENC:<n>, every 12 ms
MODE:STEP    back to SEEK commands; also the default after every connect
```

Older firmware ignores these lines.

## Firmware Build

Connect the ESP32 by USB to a computer with [PlatformIO](https://platformio.org/) and run:

```bash
pip install platformio
cd firmware/esp32-remote
pio run -e esp32dev -t upload
pio device monitor -b 115200
```

The remote is not updated with SIWWM. Flash it again when a release changes `firmware/esp32-remote`. Existing pairings normally survive; if the remote does not reconnect, use **Forget Remote** and pair again.

Pins, debounce, and encoder values are set in `firmware/esp32-remote/include/config.h`:

| Constant | Meaning |
| --- | --- |
| `ENCODER_SENSITIVITY` | encoder ticks per step (SIWWM assumes 100 in raw mode) |
| `ENCODER_FAST_TRIGGER_STEPS` | pending steps that trigger a fast `SEEK:10` |
| `ENCODER_MIN_EVENT_MS` | minimum time between `SEEK` commands |
| `ENCODER_RAW_INTERVAL_MS` | time between `ENC` reports in raw mode |
| `DEBOUNCE_MS` | button debounce time |

Keep the Bluetooth name aligned with SIWWM:

```c
#define BT_DEVICE_NAME "VCR_REMOTE"
```

## Pairing

Use **Settings > ESP32 Remote > Scan for Devices** and select `VCR_REMOTE`. To pair from a terminal instead:

```bash
sudo bluetoothctl
agent on
scan on
trust <MAC_ADDRESS>
pair <MAC_ADDRESS>
```

Do not run `connect`: BlueZ has no SPP profile, so it fails. SIWWM opens the RFCOMM connection itself and holds it. The status reads `Connected` only while that connection is up.

Check:

```bash
bluetoothctl info <MAC_ADDRESS>
```

## Rotary Encoder

- During playback, the encoder seeks by the configured slow or fast distance.
- In **Games > Pong**, it moves the paddle. OK serves and pauses, Back quits to the main menu. **Settings > Games > Paddle Sensitivity** sets how far it moves per step. Linear, low-lag control needs remote firmware with raw mode (see above); older firmware moves the paddle in steps.
- Everywhere else, it scrolls the current list: one row per step, three rows when turned fast.

The firmware sends the same `SEEK:+10` / `SEEK:-10` commands for fast turning and for the two seek buttons, so those buttons follow the same rules, including **Invert Encoder**.

## SIWWM Configuration Menu

Open **Settings > ESP32 Remote** to:

- scan for Bluetooth devices
- pair, connect, disconnect, or forget the remote
- map firmware commands to SIWWM actions
- set slow and fast encoder seek distances
- set the fast-trigger step count and encoder tick sensitivity (saved, but not applied yet: the firmware uses the values from `config.h`)
- invert the encoder direction

Settings are saved in `config/vcr-hardware.json`. Mapping `NONE` disables the selected firmware command.

The `remote` section is:

```json
"remote": {
  "enabled": true,
  "name": "VCR_REMOTE",
  "channel": 1
}
```

## Status and Troubleshooting

- Solid green: Bluetooth client connected
- Blinking red: not connected or initializing
- Orange: button feedback
- LED goes dark and the connection drops shortly after pairing: power supply too weak
- Paired but not connecting: **Forget Remote**, then pair again
- See what SIWWM receives: `sudo journalctl -u siwwm -f | grep -E "vcr.remote|vcr.input"`
- See what the remote sends: `pio device monitor -b 115200` prints `[TX] <command>` for every button
- No commands: verify CRLF, pairing, channel, and SIWWM Bluetooth support
- Reversed encoder: toggle **Invert Encoder** in the menu
- Repeated encoder events: adjust sensitivity and minimum event spacing
- Repeated button events: verify debounce and ground wiring
