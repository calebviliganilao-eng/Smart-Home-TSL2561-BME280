# Lab 5: Smart Home with ESP RainMaker & Amazon Alexa

Adapted from [jcreeredelosa-boop/Smart-home](https://github.com/jcreeredelosa-boop/Smart-home) to use the TSL2561 and BME280 multisensor from the project handout.

A complete Smart Home IoT solution built on two ESP32 microcontrollers, developed **entirely with the ESP-IDF framework** (no Arduino core). The system uses the **ESP RainMaker** cloud for remote monitoring, control, and automation, and **Amazon Alexa** for voice control.

![ESP-IDF](https://img.shields.io/badge/framework-ESP--IDF-red)
![Platform](https://img.shields.io/badge/platform-ESP32-blue)
![Cloud](https://img.shields.io/badge/cloud-ESP%20RainMaker-green)
![Voice](https://img.shields.io/badge/voice-Amazon%20Alexa-lightblue)

---

## Table of Contents

1. [Overview](#overview)
2. [Features](#features)
3. [System Architecture](#system-architecture)
4. [Hardware Requirements](#hardware-requirements)
5. [Pin Connections](#pin-connections)
6. [Software Requirements](#software-requirements)
7. [Project Structure](#project-structure)
8. [Build & Flash](#build--flash)
9. [Provisioning & Setup](#provisioning--setup)
10. [Alexa Integration](#alexa-integration)
11. [Automation Example](#automation-example)
12. [Memory Optimization](#memory-optimization)
13. [Troubleshooting](#troubleshooting)

---

## Overview

The project is split into two independent nodes that communicate through the ESP RainMaker cloud:

| Node | Role | Key Peripherals |
|------|------|-----------------|
| **Sensor Node** | Measures light intensity, temperature, humidity, and pressure and reports them to the cloud | TSL2561, BME280 |
| **Plug Node** | Switches a mains appliance through a relay, controllable from the cloud, Alexa, or a physical button | Relay module, push button |

## Features

- **BLE Wi-Fi provisioning** via QR code and the ESP RainMaker mobile app
- **Sensor readings every 10 seconds** for light intensity and temperature
- **Remote relay control** through the RainMaker mobile app
- **Voice control** with Amazon Alexa
- **Cloud automations** (e.g. *If Light (lux) < 10, turn Plug ON*)
- **Manual override** using a physical push button on the Plug node
- **Memory-optimized TLS** connection (resolves `mbedtls` out-of-memory errors)

## System Architecture

```
┌──────────────────┐                                  ┌──────────────────┐
│   Sensor Node    │                                  │    Plug Node     │
│     (ESP32)      │                                  │     (ESP32)      │
│  TSL2561 · BME280│                                  │  Relay · Button  │
└────────┬─────────┘                                  └────────┬─────────┘
         │  MQTT / TLS                        MQTT / TLS        │
         └─────────────────►  ESP RainMaker Cloud  ◄────────────┘
                                   │         │
                       ┌───────────┘         └───────────┐
                       ▼                                 ▼
              RainMaker Mobile App               Amazon Alexa Skill
          (monitor · control · automate)          (voice commands)
```

- **Sensor Node (ESP32):** Reads light (TSL2561) and temperature, humidity, and pressure (BME280), then reports readings to RainMaker and the serial monitor.
- **Plug Node (ESP32):** Drives a relay to power appliances; a push button toggles the state manually and keeps the cloud state in sync.
- **Cloud:** ESP RainMaker handles device provisioning, MQTT communication, user/device management, and mobile app synchronization.
- **Voice Control:** An Amazon Alexa skill, linked through RainMaker, exposes the Plug as a controllable smart-home device.

## Hardware Requirements

| Qty | Component | Notes |
|-----|-----------|-------|
| 2 | ESP32 development board | One per node |
| 1 | TSL2561 breakout (T/FN/CL package) | Sensor Node, I2C address 0x39 |
| 1 | BME280 breakout | Sensor Node, I2C address 0x76 when SDO is grounded |
| 1 | 2-channel 3.3 V relay module (**active low**) | Plug Node; only **IN1** is used |
| 1 | Push button | Plug Node |

> **Note:** The relay module is active-low: driving the input pin **LOW** energizes the relay.

## Pin Connections

Use two USB-powered ESP32 boards. Disconnect power before wiring. They communicate through RainMaker over Wi-Fi, so no wires run between boards.

The circuit diagram below shows both ESP32 nodes. Their GPIO pins stay separate. They communicate through RainMaker over Wi-Fi.

![Complete circuit diagram for the Sensor Node and Plug Node](wiring-tsl2561-bme280.png)

### Sensor Node

Flash `Lab5_Sensor`. Remove the LDR, DHT11, and OLED. TSL2561 and BME280 share SDA and SCL. The default addresses are 0x39 and 0x76. Ground BME280 SDO to select 0x76. Leave TSL2561 ADDR and INT disconnected.

| Peripheral | Signal | ESP32 GPIO |
|------------|--------|-----------|
| TSL2561 | SDA | GPIO 21 |
| TSL2561 | SCL | GPIO 22 |
| TSL2561 | VCC/VIN | 3V3 |
| TSL2561 | GND | GND |
| BME280 | SDA | GPIO 21 |
| BME280 | SCL | GPIO 22 |
| BME280 | VCC/VIN | 3V3 |
| BME280 | GND | GND |
| BME280 | CSB | 3V3 (selects I2C mode) |
| BME280 | SDO | GND |

### Plug Node

Use `Lab5_Plug` on the second board. The external button connects to GPIO27 and GND. The onboard LED on GPIO2 shows relay state if fitted.

The reference lists a 5 V relay module, while its firmware sets the relay active low. Check your own module's voltage and input specification before wiring. Use VIN/5V only for a module rated for 5 V and compatible with 3.3 V control. A 3.3 V module needs a suitable regulated 3.3 V supply. Use a suitable interface if the relay input requires 5 V logic or pulls the GPIO to 5 V. Never drive a bare coil from a GPIO.

| Peripheral | Signal | ESP32 GPIO |
|------------|--------|-----------|
| Relay module | IN1 (channel 1 only) | GPIO 26 |
| Relay module | VCC | Rated supply (5 V VIN for a compatible 5 V module, or regulated 3.3 V for a 3.3 V module) |
| Relay module | GND | Supply negative and ESP32 GND |
| Relay module | IN2 | Unused, keep inactive per module instructions |
| Normally open button | First contact | GPIO 27 |
| Normally open button | Second contact | GND |
| Onboard status LED | GPIO2 | Already connected if your board has this LED |

The firmware enables GPIO27's internal pull-up. Connect the button between GPIO27 and GND. On a four-leg button, use two pins that connect only while pressed. GPIO2 shows relay state on boards with an active-high onboard LED.

For a low-voltage test, connect a separate 5 V supply positive to channel 1 COM, NO to a 5 V lamp positive, and lamp negative to that supply negative. Leave NC open. Use a lamp within the supply and relay ratings. Keep mains off the breadboard and have a qualified electrician handle mains connections.

This checkout targets a regular ESP32 Dev Module, using GPIO 21 for SDA and GPIO 22 for SCL. The handout's ESP32-S3 Box Lite uses GPIO 41 for SDA and GPIO 40 for SCL. Switching boards also requires changing the PlatformIO target. The firmware checks both BME280 addresses (0x76 and 0x77) automatically. Recreate old RainMaker rules using the 0-100 `light-intensity` value.

> **Wiring tips**
> - TSL2561 and BME280 share SDA/SCL and GND. Power at 3.3 V; use I2C pull-ups to 3.3 V (typically 4.7 kΩ if absent on the breakouts). Never pull ESP32 GPIOs to 5 V.
> - Leave ADDR floating for 0x39; GND selects 0x29, 3V3 selects 0x49. Firmware checks all three TSL2561 addresses automatically. INT is unused.
> - Remove LDR, DHT11, and OLED connections from the Sensor Node.
> - Wire the external push button between Plug Node GPIO27 and GND; firmware enables the internal pull-up.
> - Take care when switching mains voltage. Use properly rated, insulated relay wiring.

## Software Requirements

- **Sensor Node:** PlatformIO Espressif32 7.1.3 (ESP-IDF 6.1.0), pinned in `platformio.ini`; RainMaker dependencies are downloaded automatically.
- **Plug Node:** original ESP-IDF/PlatformIO configuration.
- **PlatformIO** configured with `framework = espidf`
- ESP RainMaker mobile app (iOS / Android)
- Amazon Alexa mobile app and an Amazon account
- Serial terminal at **115200 baud**

## Project Structure

```
Lab5-SmartHome/
├── Lab5_Sensor/                # Sensor Node firmware (ESP-IDF)
│   ├── .vscode/                # VS Code / PlatformIO settings
│   ├── certs/                  # Certificates used for the cloud (TLS) connection
│   ├── include/
│   ├── lib/
│   ├── managed_components/     # Components fetched by the IDF Component Manager
│   ├── src/
│   │   ├── CMakeLists.txt
│   │   └── main.c              # Sensor application (TSL2561, BME280, RainMaker)
│   ├── test/
│   ├── CMakeLists.txt
│   ├── dependencies.lock       # Locked component versions
│   ├── partitions.csv          # Custom partition table
│   ├── platformio.ini          # PlatformIO config (framework = espidf)
│   ├── sdkconfig.defaults      # Default ESP-IDF configuration
│   └── sdkconfig.esp32dev      # Generated config for the esp32dev environment
│
└── Lab5_Plug/                  # Plug Node firmware (ESP-IDF)
    ├── .vscode/
    ├── include/
    ├── lib/
    ├── src/
    │   ├── CMakeLists.txt
    │   ├── idf_component.yml   # Component dependencies (e.g. RainMaker)
    │   └── main.c              # Plug application (relay, button, RainMaker)
    ├── test/
    ├── CMakeLists.txt
    ├── dependencies.lock
    ├── partitions.csv
    ├── platformio.ini
    ├── sdkconfig.defaults
    └── sdkconfig.esp32dev
```

Key files in each node:

| File | Purpose |
|------|---------|
| `src/main.c` | Application entry point (`app_main`) |
| `src/idf_component.yml` | Declares dependencies pulled in by the IDF Component Manager |
| `partitions.csv` | Partition table (app, NVS, and RainMaker factory/data partitions) |
| `sdkconfig.defaults` | Project configuration, including the `mbedtls` memory tuning |
| `dependencies.lock` | Pins exact component versions for reproducible builds |

## Build & Flash

1. Clone the repository and open it in VS Code with the PlatformIO extension.
2. Build and flash each node using the ESP-IDF framework. The Sensor Node downloads its own RainMaker dependencies. Select your actual serial port with `--upload-port COMx` if multiple boards are attached:

   ```bash
   # Sensor Node
   cd Lab5_Sensor
   pio run -t upload

   # Plug Node
   cd ../Lab5_Plug
   pio run -t upload
   ```

3. Open the serial monitor at 115200 baud:

   ```bash
   pio device monitor -b 115200
   ```

## Provisioning & Setup

1. With the serial monitor open, press the **EN** (reset) button on the board. A **QR code** is printed to the console.
2. In the **ESP RainMaker** app, add a new device and **scan the QR code**.
3. Provision the device over **BLE** to your **2.4 GHz** Wi-Fi network (ESP32 does not support 5 GHz).
4. Repeat for the second node.

Once provisioned, both devices appear in the RainMaker app.

## Alexa Integration

1. In the ESP RainMaker app, go to **Settings → Voice Services → Amazon Alexa** and link your Amazon account.
2. Open the **Amazon Alexa** app and say: *"Alexa, discover my devices."*
3. Control the Plug by voice, e.g. *"Alexa, turn on the plug."*

The Plug can be controlled in three ways, all kept in sync with the cloud:

| Method | Description |
|--------|-------------|
| RainMaker app | Toggle remotely from anywhere |
| Alexa | Voice commands |
| Physical button | Local manual override |

## Automation Example

Use the RainMaker app to link the Sensor Node to the Plug Node:

- **Trigger:** Sensor `light-intensity` greater than a room-tested threshold
- **Action:** Plug power `ON`

The handout maps measured lux to a 0-100 light-intensity value and reports BME280 temperature. Check `Sensor Status` is `OK` before relying on the readings. On a sensor read error, its previous RainMaker value remains until the next valid sample.

## Memory Optimization

Running TLS/MQTT, BLE provisioning, and RainMaker together on the ESP32 is RAM-intensive, which can trigger `mbedtls` allocation failures. This project addresses it by tuning the ESP-IDF configuration (`sdkconfig`), for example:

- Reducing the `mbedtls` buffer sizes and enabling dynamic buffer allocation
- Releasing BLE memory after provisioning completes
- Keeping task stack sizes and heap usage to what each node actually needs

Refer to each node's `sdkconfig.defaults` for the exact values used.

## Troubleshooting

| Symptom | Possible Cause / Fix |
|---------|----------------------|
| No QR code in the serial monitor | Press **EN** after opening the monitor; check the 115200 baud setting |
| Provisioning fails | Ensure the network is **2.4 GHz** and the password is correct |
| `mbedtls` out-of-memory errors | Verify the memory-optimization settings in `sdkconfig.defaults` |
| Alexa does not find the device | Re-link the skill in RainMaker, then say "discover my devices" again |
| Relay behaves inverted | The module is **active low**; confirm the GPIO logic level in firmware |
| TSL2561 or BME280 read failed | Check the shared 3.3 V I2C bus, GPIO 21/22, and sensor addresses; ground BME280 SDO for 0x76 |

### Local hardware check

The shared I2C bus runs at 100 kHz. Sensor readings do not require RainMaker provisioning. Missing sensors are retried in each sampling loop. The BME280 chip ID must be 0x60; a BMP280 is a different sensor.

1. Open the sensor's serial monitor at 115200 baud and press EN. Look for `BME280 ready` and valid light/temperature readings.
2. If sensor readings fail, check the diagnostic `I2C SDA21=... SCL22=...`. Idle should be `1/1`. A zero indicates a line held low; both high does not prove correct wiring. Disconnect USB before changing wires. Check sensor power, ground, SDA, and SCL.
3. On the plug, `Button ready: GPIO27=1` means released. Press and release the external button twice. Each press should produce one `GPIO27 button pressed` and alternate `Relay ON: GPIO26=0` / `Relay OFF: GPIO26=1`. Holding the button must not repeatedly toggle the relay. A button held low at startup must be released before it can switch the relay.
4. If GPIO27 never changes, check the button contacts and ground. If the log toggles but the relay does not click, check its rated supply, common ground, IN1-to-GPIO26 connection, and active-low compatibility. `RELAY_ACTIVE_LEVEL` in `Lab5_Plug/src/main.c` is 0 for the documented active-low module; use 1 only for a confirmed active-high module.
5. The plug's button task starts before networking. Confirm manual switching also works with Wi-Fi unavailable. After provisioning, test the RainMaker Power switch and verify that the physical button updates the app.

Keep mains disconnected during these checks. A successful upload verifies firmware transfer, not wiring or relay operation.

---

**Course Lab 5** · Built with ESP-IDF · ESP RainMaker · Amazon Alexa

## Sensor readings

The native ESP-IDF TSL2561 driver uses 402 ms integration and fixed 1x gain. It converts lux into the handout's 0-100 intensity scale. The BME280 driver provides temperature for RainMaker and humidity and pressure for serial logs. Readings refresh every 10 seconds.

Failed or saturated readings set the RainMaker sensor status to an error. The failed value is not reported. The next sample retries automatically.

Build: `pio run -d Lab5_Sensor`.

Host conversion check (GCC):

```sh
gcc -std=c11 -Wall -Wextra -Werror Lab5_Sensor/test/test_tsl2561_lux.c -lm -o test_tsl2561_lux
./test_tsl2561_lux
```

Hardware check: cover/uncover the TSL2561 and warm the BME280 gently with a fingertip. Verify readings change in the serial monitor and RainMaker. Reopen RainMaker after flashing to refresh its device parameters.

Sensor dependencies are generated from `src/idf_component.yml` and `dependencies.lock`; downloaded `managed_components/` files are excluded from version control. The existing legacy I2C driver builds with ESP-IDF 6.1 but is deprecated; migrate it before upgrading to ESP-IDF 7.
