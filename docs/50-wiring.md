# Wiring

Turn off the power before you change any wiring. Connect the grounds of all parts: Pi, power supply, latch, servos, amplifier, and display.

## OLED

| OLED | Raspberry Pi |
| --- | --- |
| VCC | 3.3 V, pin 1 |
| GND | ground, pin 6 |
| SDA | GPIO2, pin 3 |
| SCL | GPIO3, pin 5 |

## Amplifier

| Amplifier | Raspberry Pi |
| --- | --- |
| VIN | 5 V, pin 2 or 4 |
| GND | ground |
| BCLK | GPIO18, pin 12 |
| LRC | GPIO19, pin 35 |
| DIN | GPIO21, pin 40 |

## Servos

| Servo | Signal | Power |
| --- | --- | --- |
| 1, tape motor | GPIO13, pin 33 | 5 V from the supply, not from a GPIO pin |
| 2, door | GPIO12, pin 32 | 5 V from the supply, not from a GPIO pin |

## Buttons and Switches

Connect each button or switch between its GPIO and ground. No resistors are needed. The pins are in the [GPIO overview](10-hardware.md#gpio-overview).

## Power Latch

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

### How It Works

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

D1 must be a Schottky diode, with the anode at node G and the cathode at node B. There is no R3.

The pins are set up by the [hardware block in config.txt](../INSTALL.md#hardware-block-in-configtxt).

## Commissioning Checklist

1. Verify Q1 source, drain, and pinout against the datasheet.
2. Verify D1 orientation: anode at node G, cathode at node B.
3. Verify common ground between supply, Pi, latch, OLED, and servos.
4. Verify GPIO4 is immediate high during cold boot and remains high in operation.
5. Verify GPIO11 is high at rest and low while SW1 is pressed.
6. Verify the Pi 5 V rail remains above approximately 4.75 V under load.
7. Verify Q2 and Q1 gate state on cold start and shutdown.
8. Verify OLED at `/dev/i2c-1`.
9. Verify PWM under `/sys/class/pwm/pwmchip0/npwm`.
10. Verify GPIO4 and GPIO11 are absent from `vcr-hardware.json`.
11. Test repeated cold start, release, shutdown, power-off, and restart cycles.
