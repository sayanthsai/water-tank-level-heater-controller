# Water Tank Level and Heater Controller

Keeps two water tanks filled and heats the upper one, with a live web page.

**Board:** ESP32 Dev Module

## Photos

![Water Tank Level and Heater Controller photo](images/photo.png)

## Circuit diagram

![Water Tank Level and Heater Controller circuit diagram](images/circuit.png)

## How it works

- Ultrasonic sensors measure both tank levels.
- The pump fills the top tank and a solenoid valve fills the bottom tank. Each starts below 30% and stops when full.
- A thermocouple controls the heater, which switches off if the sensor fails.

## Wiring

| Part | Part pin | GPIO |
|---|---|---|
| Top ultrasonic sensor | TRIG | 18 |
| Top ultrasonic sensor | ECHO | 21 |
| Bottom ultrasonic sensor | TRIG | 22 |
| Bottom ultrasonic sensor | ECHO | 17 |
| MAX6675 thermocouple | CS | 23 |
| MAX6675 thermocouple | SO | 19 |
| MAX6675 thermocouple | SCK | 5 |
| Heater relay | IN | 13 |
| Solenoid relay | IN | 14 |
| Pump relay | IN | 27 |

Also connect power and ground for every part.

## Libraries

Use the esp32 board package by Espressif, version 3.x.

Install these from the Arduino Library Manager:

- ESP Async WebServer (ESP32Async)
- Async TCP (ESP32Async)
- ArduinoJson
- MAX6675 library

## Setup

1. Open [`water-tank-level-heater-controller.ino`](water-tank-level-heater-controller.ino) in the Arduino IDE and choose the board.
2. Replace these values in the code with your own:
   - `CHANGE_ME_1234` (the password for the network this device makes, at least 8 characters)
3. Upload the sketch and open the Serial Monitor to check that it starts.

## Notes

- A mains heater near water is dangerous. Add a hardware thermal cut-out and earth leakage protection.
- The code does not stop the heater when the tank is empty.
