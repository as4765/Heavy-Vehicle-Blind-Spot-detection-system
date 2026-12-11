# 🚛 Heavy Vehicle Blind Spot Detection and Warning System

## 📌 Project Overview
The Heavy Vehicle Blind Spot Detection and Warning System is an embedded systems project designed to improve road safety by detecting objects and vehicles in the blind spots of heavy vehicles.

The system uses four ultrasonic sensors connected to an ESP32 controller to monitor the left and right sides of a vehicle. When an object enters a predefined detection zone, the system provides visual and audio alerts to warn the driver.

## 🎯 Objectives
- Detect objects in the blind spots of heavy vehicles.
- Monitor both left and right sides of the vehicle.
- Provide real-time warnings using LEDs and a buzzer.
- Reduce accidents caused by blind spot visibility limitations.

## 🛠️ Hardware Components
- ESP32 Development Board
- 4 × HC-SR04 Ultrasonic Sensors
- 4 × Red LEDs
- Active Buzzer
- Resistors
- Breadboard
- Jumper Wires
- 5V Power Supply

## ⚙️ Working Principle
The four ultrasonic sensors continuously monitor the designated blind spot areas.

The ESP32 receives the echo signals, calculates the distance of nearby objects and compares the measured distance with predefined thresholds.

### Detection and Alert Mechanism
| Distance | Alert |
|---|---|
| Above 2 m | No warning |
| 1–2 m | Corresponding LED ON |
| Below 1 m | LED and buzzer ON |

## 🔌 Sensor Placement
- S1 – Left Front
- S2 – Left Rear
- S3 – Right Front
- S4 – Right Rear

## 💻 Technologies Used
- ESP32
- Arduino IDE
- Embedded C/C++
- Ultrasonic Distance Measurement

## 📂 Repository Contents
- `firmware/` – ESP32 program
- `hardware/` – Component details and circuit diagrams
- `documentation/` – Project report and working principle
- `images/` – Prototype and hardware photographs
- `test-results/` – Testing observations

## 🚀 Applications
- Heavy trucks
- Buses
- Commercial vehicles
- Industrial transportation vehicles

## 🔮 Future Enhancements
- Integration of an OLED display.
- Vibration-based driver alerts.
- Improved weather-resistant sensor installation.
- Vehicle-specific detection zone calibration.

## 👨‍💻 Project Status
Completed – Working Prototype.

## 📜 License
For educational and academic purposes.
