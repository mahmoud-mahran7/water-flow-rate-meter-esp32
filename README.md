# Water Flow Rate Meter (ESP32 + MQTT)

> Real-time home water-flow monitoring with an **ESP32**, a **YF-S201** flow sensor, an **SSD1306 OLED** and **MQTT** telemetry — an academic *Embedded Systems* course project (Project No. 14), simulated on [Wokwi](https://wokwi.com/projects/450713383462699009).

![ESP32](https://img.shields.io/badge/ESP32-Arduino-blue)
![MQTT](https://img.shields.io/badge/MQTT-HiveMQ%20public%20broker-purple)
![Simulator](https://img.shields.io/badge/Simulated%20on-Wokwi-green)
![Type](https://img.shields.io/badge/Type-Academic%20Project-lightgrey)

## Overview

The device counts the pulses produced by a Hall-effect flow sensor, converts them to **instantaneous flow (L/min)** and **cumulative volume (L)**, shows both on a small OLED, sounds a buzzer when the flow exceeds a threshold, and publishes the readings as JSON over **MQTT** so a phone app or dashboard can display them in real time.

**Project type:** Academic course project (team of seven). The design was **built and demonstrated in the Wokwi simulator** — a push button stands in for the sensor pulses. It has **not** been validated on physical hardware or against a calibrated reference, so no accuracy figures are claimed.

## Features

- Interrupt-driven pulse counting on GPIO 27 (atomic read-and-reset every second)
- Flow rate (L/min) and total volume (L) computed once per second
- OLED UI alternating between a *measurements* screen and a *network status* screen
- Buzzer alarm when flow is above a configurable threshold
- JSON telemetry published every second: `{"flow_rate": …, "total_flow": …, "alert": …}`
- Remote command: publish `reset` to `home/water/commands` to zero the total
- Automatic MQTT reconnection in the main loop

## Tech Stack

| Area | Tools |
|---|---|
| MCU | ESP32 DevKit (Arduino framework, C++) |
| Sensor / actuators | YF-S201 flow sensor, 0.96" SSD1306 OLED (I²C), buzzer |
| Libraries | `WiFi`, `PubSubClient`, `Adafruit GFX`, `Adafruit SSD1306`, `ArduinoJson` |
| Protocol | MQTT over Wi-Fi (public broker `broker.hivemq.com:1883`) |
| Simulation | Wokwi |

## Architecture

![Block diagram](docs/block-diagram.png)

```mermaid
flowchart LR
    S[YF-S201<br/>flow sensor] -- pulses --> I[ISR on GPIO 27<br/>pulseCount++]
    I --> C[calculateFlow every 1 s<br/>L/min and litres]
    C --> D[OLED SSD1306<br/>I2C GPIO 21/22]
    C --> B[Buzzer<br/>GPIO 14]
    C --> M[MQTT publish<br/>home/water/flow_data]
    M --> H[(broker.hivemq.com)]
    H --> P[Phone MQTT app / dashboard]
    P -- reset --> R[home/water/commands]
    R --> C
```

### Pin map

| Signal | ESP32 pin |
|---|---|
| Flow sensor signal (interrupt, `INPUT_PULLUP`, rising edge) | GPIO 27 |
| Buzzer | GPIO 14 |
| OLED SDA / SCL | GPIO 21 / GPIO 22 |
| OLED VCC / GND | 3V3 / GND |

### How the flow is calculated

For the YF-S201 the pulse frequency is `f [Hz] = 7.5 × Q [L/min]`. With a 1-second measurement window:

```
flowRate  [L/min] = (pulses / 1 s) / 7.5
totalFlow [L]    += flowRate × (1 s / 60)
```

For example 75 pulses in one second ⇒ 10 L/min ⇒ 0.167 L added to the total.

> **Fix applied in this repository:** the original submission computed `(pulses / 7.5) × 60`, which overstates the flow rate by a factor of 60 (an L/hour-like number shown as L/min) and, because the total was integrated from that value, makes the total grow 60 × too fast. The corrected formula is above. Because the Wokwi push button cannot realistically produce the ≥ 75 pulses/s needed for 10 L/min, the sketch has a `SIMULATION_MODE` switch (see below) so the alarm can still be demonstrated.

### MQTT topics

| Topic | Direction | Payload |
|---|---|---|
| `home/water/flow_data` | device → broker | `{"flow_rate":0.8,"total_flow":1.2,"alert":false}` |
| `home/water/commands` | broker → device | `reset` (zeroes the total volume) |

## Screenshots

| Wokwi simulation (ESP32, OLED, buzzer, button) |
|---|
| ![Wokwi simulation](docs/wokwi-simulation.png) |

*Image taken from the course presentation; it shows the simulated circuit and the OLED network-status screen.*

## Setup

### Option A — run in the Wokwi simulator (recommended)

1. Open the original project: <https://wokwi.com/projects/450713383462699009>, **or** create a new *ESP32* project at [wokwi.com](https://wokwi.com) and replace its files with the contents of [`wokwi/`](wokwi): `sketch.ino`, `diagram.json`, `libraries.txt`.
2. Press **Start**. The sketch joins the simulator's `Wokwi-GUEST` network and connects to the public HiveMQ broker.
3. Press the red **Flow Simulator** button rapidly (≈ 4 presses per second) — the OLED shows the flow, and the buzzer sounds when the rate passes the simulation threshold.
4. Watch the data in any MQTT client subscribed to `home/water/flow_data` on `broker.hivemq.com` (e.g. MQTTX, MQTT Explorer or a phone MQTT dashboard app).

### Option B — real hardware

1. Wire the ESP32 as in the pin map above and connect the YF-S201 signal wire to GPIO 27 (power it according to the sensor spec; a 5 V sensor output needs level shifting / a divider before the 3.3 V ESP32 pin).
2. In `wokwi/sketch.ino` set `#define SIMULATION_MODE 0` (alert threshold 10 L/min), and replace `ssid` / `password` with your Wi-Fi.
3. Install the libraries from `libraries.txt` in the Arduino IDE (or PlatformIO) and upload.

## Environment Variables / Configuration

The firmware has no environment variables; configuration is a handful of constants at the top of `sketch.ino`:

| Constant | Default | Meaning |
|---|---|---|
| `ssid`, `password` | `Wokwi-GUEST`, *(empty)* | Wi-Fi credentials — **never commit real ones** |
| `mqtt_server`, `mqtt_port` | `broker.hivemq.com`, `1883` | MQTT broker |
| `CALIBRATION_FACTOR` | `7.5` | Pulses per second per L/min (YF-S201) |
| `SIMULATION_MODE` | `1` | `1` = alert above 0.5 L/min (demo); `0` = alert above 10 L/min |
| `MEASURE_INTERVAL` | `1000` ms | Measurement / publish period |

## Testing

There is no automated test suite for the firmware. Verification was done by running the Wokwi simulation. The corrected flow formula was checked by hand against the datasheet relation (75 pulses/s ⇒ 10 L/min ⇒ 0.167 L per second). The corrected sketch was **not recompiled or re-simulated** while preparing this repository — open it in Wokwi and run it before presenting.

## API Documentation

The device exposes an MQTT interface only (see *MQTT topics* above). There is no HTTP API and no companion mobile app in this repository; any generic MQTT dashboard app can subscribe to the telemetry topic.

## Limitations & Future Work

- **Public broker, no authentication or TLS:** anyone who knows the topic names can read the data or send `reset`. Use a private broker (or at least a unique topic prefix) with credentials for anything beyond a demo.
- A fixed MQTT client ID (`ESP32_WaterFlow_Meter`) can collide with other users of the same public broker; derive it from the chip ID.
- The MQTT reconnect attempt is blocking, so the display and measurements can stall while the broker is unreachable.
- Hard-coded Wi-Fi credentials; a provisioning flow or `secrets.h` would be better.
- Ideas from the project report: persistent logging (SD / cloud), battery backup, sensor calibration, smart-home integration.

## License

No license file is included; all rights reserved by the authors until one is added.
