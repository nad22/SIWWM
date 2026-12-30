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

## Raw Mode

After every connect, SIWWM asks the remote for raw mode. In it, SIWWM does the scaling and the long presses:

```text
SIWWM -> remote    MODE:RAW            switch raw mode on
SIWWM -> remote    MODE:STEP           back to SEEK commands; also the default after every connect
remote -> SIWWM    CAPS:RAW,HOLD       answer to MODE:RAW
remote -> SIWWM    ENC:<n>             encoder ticks since the last report, every 12 ms
remote -> SIWWM    RELEASE:<command>   a button was let go
```

Firmware from before SIWWM v1.0.122 does not report releases, and firmware from before v1.0.121 ignores `MODE:RAW`. Such remotes keep working, but without long presses and, without raw mode, without the menu and video sensitivity. Flash the current firmware to get them.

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
| `ENCODER_SENSITIVITY` | encoder ticks per step in step mode (raw mode always counts 100) |
| `ENCODER_FAST_TRIGGER_STEPS` | pending steps that trigger a fast `SEEK:10` in step mode |
| `ENCODER_MIN_EVENT_MS` | minimum time between `SEEK` commands in step mode |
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

- During playback, the encoder seeks. **Encoder Slow Seek** is the distance per step. Turning faster than **Fast Trigger** steps per second uses **Encoder Fast Seek**, which is the distance per ten steps.
- In **Games**, it moves the paddle. **Settings > Games > Paddle Sensitivity** sets how far it moves per step.
- Everywhere else, it scrolls the current list, one row per step.

One turn has about 24 steps. **Menu Sensitivity** and **Video Sensitivity** scale the number of steps: at 200 % half a turn does what a full turn does at 100 %.

The +10 and -10 buttons always seek 10 seconds, or scroll three rows in a list. They can be mapped like any other button. With firmware that has no raw mode they send the same command as fast turning and follow its settings, including **Invert Encoder**.

## Long Press

- **FF / RW, short press:** spool until Play is pressed. Each further press goes to the next speed. The speeds are multiples of normal playback, 2x or more; low speeds look smoothest.
- **FF / RW, held for half a second or longer:** spool only while the button is held, then play.
- **Up / Down / Left / Right, held:** repeat in lists, glide in games.
- **OK, held:** keeps firing in Static Storm and Tape Drift.

FF and RW on the front panel work the same way.

## Games

| Game | OK | Up / Down |
| --- | --- | --- |
| Pong | serve, pause | move the paddle |
| Tape Breaker | start the ball, pause | pause |
| Static Storm | start, fire | pause |
| Tape Drift | start, fire | Up: thrust (hold), Down: pause |

Left / Right steer in all games but Pong. Back quits to the main menu.

**Tape Breaker:** clear all blocks. A block takes one to three hits, shown by its color. Some drop a power-up to catch with the paddle:

| Label | Effect |
| --- | --- |
| LP | wide paddle for 18 s |
| SLO | slow ball for 12 s |
| DUB | two more balls |
| HEAD | ball cuts through blocks for 7 s |
| TAB | floor that saves one ball |
| EXT | extra tape (life) |

**Static Storm:** shoot the interference before it reaches the bottom. A hit costs 25 % of the signal, interference that gets through costs 10 %, and a cleared wave restores 15 %. The game ends without a signal.

**Tape Drift:** turn the ship and break up the drifting cassettes. A cassette breaks into two reels, a reel into two screws. One turn of the encoder is one turn of the ship. From wave 2 on, magnets cross the field and pull in the ship and its shots; three hits destroy one. Every 5000 points give an extra life.

### Sound

Game sounds play on the internal speaker (`sounds.device` in `config/vcr-hardware.json`). Set the volume with Left / Right on **Sound Volume** at the end of the games list, or in **Settings > Games**. It is independent of the VCR sound volume. The speaker accepts one source at a time, so tape sounds and videos interrupt game sounds.

## SIWWM Configuration Menu

Open **Settings > ESP32 Remote** to:

- scan for Bluetooth devices
- pair, connect, disconnect, or forget the remote
- map firmware commands to SIWWM actions
- set slow and fast encoder seek distances
- set the turning speed from which the fast distance applies
- set the encoder sensitivity for menus and for video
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
- Encoder moves too far or not far enough: adjust Menu Sensitivity or Video Sensitivity
- Holding a button has no effect: flash the current remote firmware
- Repeated button events: verify debounce and ground wiring
