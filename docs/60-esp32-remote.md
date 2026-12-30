# ESP32 Bluetooth Remote

The ESP32 remote advertises as `VCR_REMOTE` and sends line-oriented commands over Bluetooth Serial/SPP/RFCOMM.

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

The ESP32 firmware is maintained alongside the VCR-RPi hardware project. Build and upload it from that firmware directory with PlatformIO:

```bash
pio run -e esp32dev -t upload
pio device monitor -b 115200
```

Keep the Bluetooth name aligned with SIWWM:

```c
#define BT_DEVICE_NAME "VCR_REMOTE"
```

## Pairing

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
- In **Games > Pong**, it moves the paddle. OK serves and pauses, Back quits to the main menu. **Settings > Games > Paddle Sensitivity** sets how far it moves per step. Linear, low-lag control needs remote firmware with raw mode (see below); older firmware moves the paddle in steps.
- Everywhere else, it scrolls the current list: one row per step, three rows when turned fast.

The firmware sends the same `SEEK:+10` / `SEEK:-10` commands for fast turning and for the two seek buttons, so those buttons follow the same rules, including **Invert Encoder**.

## SIWWM Configuration Menu

Open **Settings > ESP32 Remote** to:

- scan for Bluetooth devices
- pair, connect, disconnect, or forget the remote
- map firmware commands to SIWWM actions
- set slow and fast encoder seek distances
- set the fast-trigger step count and encoder tick sensitivity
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
- No commands: verify CRLF, pairing, channel, and SIWWM Bluetooth support
- Reversed encoder: toggle **Invert Encoder** in the menu
- Repeated encoder events: adjust sensitivity and minimum event spacing
- Repeated button events: verify debounce and ground wiring
