# ESP32 Lab Water Purification Controller

Controls one feed pump (motor) and one product valve from tank level and water conductivity. Shows conductivity on a 20x4 LCD and raises an alarm when the water goes out of range.

**Run it in your browser (no hardware needed):** https://wokwi.com/projects/484574360436130817

## What it does

| State | Pump | Valve | Alarm | When |
|---|---|---|---|---|
| STANDBY | off | closed | – | Tank full (high float wet) |
| FILLING | on | open | – | Tank not full and conductivity OK |
| RINSE | on | closed (to drain) | short beep, flashing red LED | Conductivity above the limit for more than 3 s |
| FAULT | off | closed | fast beep, steady red LED | Rinse did not recover within 15 s, pump ran too long, or float switches disagree |

- High-conductivity limit is adjustable (1–30 µS/cm) with hysteresis, so the valve does not chatter near the limit.
- A short spike above the limit only shows `HIGH` on the display; action starts after 3 s.
- Pump run-time limit protects against a stuck float or a dry tank.
- High float wet while low float dry is treated as a sensor fault.
- Faults latch until the operator presses ACK, and COND HIGH clears only once the water is good again.
- Every state change is logged on the serial port.

Timings in `controller.h` are shortened for the simulation (pump limit 60 s, rinse 15 s). On real hardware they are set to suit the plant.

## Simulation controls

| Part | Pin | Stands in for |
|---|---|---|
| Left potentiometer | GPIO34 | Conductivity probe, 0–50 µS/cm |
| Right potentiometer | GPIO35 | High-conductivity limit, 1–30 µS/cm |
| Left slide switch (right = wet) | GPIO26 | Low float switch |
| Right slide switch (right = wet) | GPIO27 | High float switch |
| ACK button | GPIO32 | Fault acknowledge |
| Relay 1 / Relay 2 | GPIO16 / GPIO17 | Pump contactor / solenoid valve |
| Buzzer, red LED, green LED | GPIO25, 4, 2 | Alarm and "water OK" |
| 20x4 I2C LCD | SDA 21, SCL 22 | Operator display |

Try it: start the simulation (tank empty, pump runs) → turn the left pot up → RINSE after 3 s → FAULT after 15 s → turn it back down and press ACK.

## Files

- `controller.h` – the control logic as a plain C++ class with no Arduino calls, so it can be unit-tested on a PC.
- `sketch.ino` – ESP32 side: reads inputs, drives relays, buzzer, LEDs and LCD.
- `diagram.json`, `libraries.txt` – Wokwi circuit and library list.
- `test/test_controller.cpp` – host unit tests for the control logic.

## Unit tests

```
cd test
g++ -std=c++17 -I.. test_controller.cpp -o test_controller && ./test_controller
```

Output: `PASS: 18 checks, 0 failures` (fill, stop at full, spike filtering, rinse, hysteresis, COND HIGH fault and ACK, pump timeout, run timer across a rinse, float error).

## Moving to real hardware

- Replace the left pot with an EC probe and interface board sized for the water range (cell constant K≈0.1 for pure water), with a DS18B20 for temperature compensation to 25 °C.
- Float switches wire to GND with the internal pull-ups, as in the simulation.
- Relay outputs drive the pump contactor and the solenoid valve through suitably rated relays or SSRs; mains wiring is done by an electrician.

Author: Chaitanya Kalagara
