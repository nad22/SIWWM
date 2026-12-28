# Servo Configuration

SIWWM controls servos through Linux hardware PWM. It does not use software PWM or bit-banging.

## Runtime Configuration

The default values in `config/vcr-hardware.json` are:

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

## PWM Assignments

The standard firmware block enables:

```ini
dtoverlay=pwm-2chan,pin=12,func=4,pin2=13,func2=4
```

- GPIO12 corresponds to the PWM0/servo2 channel.
- GPIO13 corresponds to the PWM1/servo1 channel.
- Servo1 is configured as PWM channel 1.
- Servo2 is configured as PWM channel 0.

## Servo1: Load/Eject Motor

Servo1 is a continuous or mechanically limited motor controlled by pulse duration:

- Stop: 1480 us
- Eject: 1520 us
- Load: 1440 us
- Eject maximum run: 1.5 seconds
- Load maximum run: 10 seconds

The safety monitor stops Servo1 if:

- the load switch is released
- the load endstop is active during load
- PWM/GPIO state cannot be read
- the maximum runtime expires
- the application shuts down

## Servo2: Door/Mechanism Position

Servo2 uses pulse values derived from configured angles:

```text
pulse_us = 500 + (angle * 1900 / 180)
```

Defaults:

- Closed angle: 170 degrees
- Open angle: 10 degrees
- Speed: 700 degrees/second
- Smooth ramp: enabled

## Load Sequence

1. The LOAD button starts the load sequence.
2. Servo1 starts with the load pulse.
3. Servo2 opens or closes according to the mechanical sequence.
4. Servo1 stops if the load endstop activates or 10 seconds expire.

## Eject Sequence

1. The EJECT button starts eject unless load/eject safety is already active.
2. The sequence waits 1 second.
3. Servo2 moves to the open position.
4. Servo1 eject pulse runs for up to 1.5 seconds.
5. Servo2 closes after the configured open hold.
6. Servo1 returns to the stop pulse.

## Safety Warnings

- Servo power must not be supplied directly by GPIO pins.
- Use a servo supply and common ground if mechanical load exceeds the Pi rail.
- Calibrate stop pulses before full mechanical installation.
- Keep endstop wiring and runtime limits active during commissioning.
- Never leave servo control dependent only on a UI setting.
