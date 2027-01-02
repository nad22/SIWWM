# Servos

Servo 1 is the tape motor. Servo 2 moves the door of the tape slot. SIWWM drives both with the hardware PWM of the Pi.

**Warning:** never power a servo from a GPIO pin. Use a supply that is strong enough, and connect its ground to the Pi.

## Calibration

Do this before you install the mechanism, in **Settings > VCR Hardware**:

1. Set **Servo 1 Stop** to the value at which the motor stands still.
2. Set **Servo 1 Load** and **Servo 1 Eject** a little below and above it. The further from the stop value, the faster it turns. If it turns the wrong way, swap the two.
3. Set **Door Closed** and **Door Open** to the end positions of the door.
4. Load and eject a cassette. Adjust the delays and motor limits if needed.

| Setting | Default | Meaning |
| --- | ---: | --- |
| Servo 1 Stop | 1480 us | motor stands still |
| Servo 1 Eject | 1520 us | motor pushes the cassette out |
| Servo 1 Load | 1440 us | motor pulls the cassette in |
| Door Closed / Door Open | 170° / 10° | door positions |
| Eject Start Delay | 1.0 s | wait before the door opens |
| Door to Eject Delay | 0.5 s | wait between door and motor |
| Door Hold Time | 1.5 s | door stays open after ejecting |
| Eject Motor Limit | 1.5 s | longest run of the motor when ejecting |
| Load Motor Limit | 10 s | longest run of the motor when loading |

## Loading

1. You push the cassette in until it closes the LOAD switch.
2. Servo 1 starts and pulls it in with gears.
3. Servo 1 stops when the end switch closes, when the LOAD switch opens, or after 10 seconds.

The gears hold the cassette in place until you eject it.

## Ejecting

EJECT moves the motor only if both switches are closed, which means a cassette is fully loaded.

1. Playback stops. SIWWM waits for the start delay.
2. Servo 2 opens the door.
3. After the door delay, servo 1 pushes the cassette out. It stops when the LOAD switch opens, or after 1.5 seconds.
4. After the hold time, servo 2 closes the door.

If a pin cannot be read or SIWWM ends, servo 1 stops at once.

## PWM Channels

| Servo | GPIO | Channel |
| --- | ---: | ---: |
| 1, tape motor | 13 | 1 |
| 2, door | 12 | 0 |

They are turned on in `config.txt`:

```ini
dtoverlay=pwm-2chan,pin=12,func=4,pin2=13,func2=4
```

The door angle becomes a pulse of `500 + angle * 1900 / 180` microseconds.

## Configuration File

These are the defaults of the `servos` section in `vcr-hardware.json`:

```json
"servos": {
  "enabled": true,
  "pulse_min_us": 500,
  "pulse_max_us": 2400,
  "frequency_hz": 50,
  "period_ns": 20000000,
  "move_settle_sec": 0.3,
  "release_after_move": false,
  "pwm_chip": "pwmchip0",
  "eject_on_boot": false,
  "servo1": {
    "pwm_channel": 1,
    "stop_pulse_us": 1480,
    "eject_pulse_us": 1520,
    "load_pulse_us": 1440
  },
  "servo2": {
    "pin": 12,
    "pwm_channel": 0,
    "closed_angle": 170,
    "open_angle": 10,
    "speed_deg_per_sec": 700,
    "smooth_ramp": true
  },
  "eject": {
    "servo1_max_run_sec": 1.5,
    "start_delay_sec": 1.0,
    "door_delay_sec": 0.5,
    "door_open_hold_sec": 1.5,
    "boot_step_delay_sec": 5.0
  },
  "load": {
    "servo1_max_run_sec": 10.0
  }
}
```
