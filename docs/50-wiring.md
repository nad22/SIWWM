# Wiring and Commissioning

## OLED

| OLED Pin | Raspberry Pi |
| --- | --- |
| VCC | 3.3 V, pin 1 |
| GND | Ground, pin 6 |
| SDA | GPIO2/SDA1, pin 3 |
| SCL | GPIO3/SCL1, pin 5 |

## I2S Amplifier

| Amplifier Pin | Raspberry Pi |
| --- | --- |
| VIN | 5 V, pin 2 or 4 |
| GND | Ground |
| BCLK | GPIO18, pin 12 |
| LRC | GPIO19, pin 35 |
| DIN | GPIO21, pin 40 |

## Direct Buttons

Wire each button between GPIO and ground. SIWWM applies pull-ups and active-low debounce.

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
| Clock/Counter | 20 | 38 |

## Power Latch Schematic

```mermaid
flowchart LR
    classDef power fill:#2c2416,stroke:#d4a359,color:#f3d299,stroke-width:1px;
    classDef part fill:#19281e,stroke:#68a378,color:#c8e6cf,stroke-width:1px;
    classDef gpio fill:#162433,stroke:#5d9cec,color:#b8d6f8,stroke-width:1px;

    PSU["Power Supply +5V"]:::power
    GND["Common Ground GND"]:::power
    RPI["Raspberry Pi 4<br/>5V Pin 2 or 4"]:::power

    Q1["Q1 Logic-Level P-MOSFET<br/>(NDP6020P / FQP27P06)<br/>Source -> Drain"]:::part
    R1["R1 10k"]:::part
    KG["Node G<br/>Q1 Gate"]:::part
    D1["D1 1N5819 Schottky<br/>Anode: G<br/>Cathode: B"]:::part
    KB["Node B"]:::part
    R4["R4 10k"]:::part
    R2["R2 1k"]:::part
    Q2["Q2 BC547 NPN<br/>Collector -> Emitter"]:::part

    GPIO4["GPIO4<br/>Pin 7<br/>gpio-poweroff"]:::gpio
    GPIO11["GPIO11<br/>Pin 23<br/>gpio-shutdown"]:::gpio
    SW1["SW1 Power Button"]:::gpio

    PSU -->|Source| Q1
    Q1 -->|Drain| RPI
    PSU --> R1 --> KG
    KG -->|Anode| D1 -->|Cathode| KB
    KB --> R4 --> GPIO11
    KB --> SW1 --> GND
    GPIO4 --> R2 -->|Base| Q2
    KG -->|Collector| Q2
    Q2 -->|Emitter| GND
    GND --> RPI
```

## Power Latch Operation

- Q1 source connects to incoming +5 V.
- Q1 drain connects to the Raspberry Pi 5 V input.
- R1 holds Q1 gate high while cold/unpowered.
- Pressing SW1 pulls node B to ground and node G low through D1.
- GPIO4 rises immediately during boot/reset and turns Q2 on.
- Q2 holds node G low after SW1 is released.
- D1 prevents latch ground from reaching node B/GPIO11.
- GPIO11 is high at rest and low during a power-button press.
- `gpio-shutdown` requests clean shutdown.
- `gpio-poweroff` drives GPIO4 low at shutdown completion and releases Q1.

D1 must be 1N5819 Schottky with anode at node G and cathode at node B. R3 is not installed.

## Firmware Block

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

The SIWWM installer normalizes this block and removes legacy GPIO10 latch entries. GPIO10 remains Reserve1.

## OLED Clock

At application boot, the OLED clock starts at `00:00:00`. Open **Settings > VCR Hardware** and choose either:

- **Manual:** adjust the clock hour and minute. The clock starts from the entered value and advances locally.
- **NTP:** enable system time synchronization through `timedatectl`. The OLED uses the Raspberry Pi system clock.

The clock source and manual start value are stored in `config/vcr-hardware.json`.

## Commissioning Checklist

1. Verify Q1 source, drain, and pinout against the datasheet.
2. Verify D1 orientation: anode at node G, cathode at node B.
3. Confirm R3 is absent.
4. Verify common ground between supply, Pi, latch, OLED, and servos.
5. Verify GPIO4 is immediate high during cold boot and remains high in operation.
6. Verify GPIO11 is high at rest and low while SW1 is pressed.
7. Verify the Pi 5 V rail remains above approximately 4.75 V under load.
8. Verify Q2 and Q1 gate state on cold start and shutdown.
9. Verify OLED at `/dev/i2c-1`.
10. Verify PWM under `/sys/class/pwm/pwmchip0/npwm`.
11. Verify GPIO4 and GPIO11 are absent from `vcr-hardware.json`.
12. Test repeated cold start, release, shutdown, power-off, and restart cycles.
