// Lab water purification controller - ESP32 (Wokwi simulation)
//
// Simulation stand-ins:
//   POT "COND"  (GPIO34) -> conductivity probe, 0-50 uS/cm
//   POT "LIMIT" (GPIO35) -> high-conductivity setpoint, 1-30 uS/cm
//   Switch LOW  (GPIO26) -> low float switch  (ON = water at low level)
//   Switch HIGH (GPIO27) -> high float switch (ON = tank full)
//   Button ACK  (GPIO32) -> fault acknowledge
// Outputs:
//   Relay MOTOR (GPIO16), Relay VALVE (GPIO17), buzzer (GPIO25),
//   red alarm LED (GPIO4), green "water OK" LED (GPIO2), 20x4 I2C LCD (SDA 21, SCL 22)
//
// On real hardware the COND pot is replaced by an EC probe + interface board
// (temperature-compensated with a DS18B20); the control logic is unchanged.

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include "controller.h"

const int PIN_COND   = 34;
const int PIN_LIMIT  = 35;
const int PIN_LOW    = 26;
const int PIN_HIGH   = 27;
const int PIN_ACK    = 32;
const int PIN_MOTOR  = 16;
const int PIN_VALVE  = 17;
const int PIN_BUZZER = 25;
const int PIN_RED    = 4;
const int PIN_GREEN  = 2;

LiquidCrystal_I2C lcd(0x27, 20, 4);
Controller ctl;

// ACK is latched by an interrupt so even a very short tap is not missed.
volatile bool ackFlag = false;
void IRAM_ATTR onAck() { ackFlag = true; }

float readCond() {
  // Average a few samples to smooth ADC noise.
  long sum = 0;
  for (int i = 0; i < 8; i++) sum += analogRead(PIN_COND);
  return (sum / 8) * 50.0f / 4095.0f;
}

float readLimit() {
  int raw = analogRead(PIN_LIMIT);
  return 1.0f + raw * 29.0f / 4095.0f;
}

const char* stateText(State s) {
  switch (s) {
    case State::STANDBY: return "STANDBY";
    case State::FILLING: return "FILLING";
    case State::RINSE:   return "RINSE TO DRAIN";
    case State::FAULT:   return "FAULT";
  }
  return "";
}

void lcdLine(int row, const char* text) {
  char buf[21];
  snprintf(buf, sizeof(buf), "%-20s", text);
  lcd.setCursor(0, row);
  lcd.print(buf);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LOW, INPUT_PULLUP);
  pinMode(PIN_HIGH, INPUT_PULLUP);
  pinMode(PIN_ACK, INPUT_PULLUP);
  pinMode(PIN_MOTOR, OUTPUT);
  pinMode(PIN_VALVE, OUTPUT);
  pinMode(PIN_RED, OUTPUT);
  pinMode(PIN_GREEN, OUTPUT);
  analogReadResolution(12);
  attachInterrupt(digitalPinToInterrupt(PIN_ACK), onAck, FALLING);

  lcd.init();
  lcd.backlight();
  lcdLine(0, "Lab water controller");
  lcdLine(1, "Starting...");
  delay(1000);
  Serial.println("Lab water controller started");
}

void loop() {
  static uint32_t lastLcd = 0;
  static State lastState = State::STANDBY;
  uint32_t now = millis();

  ctl.cfg.condLimit = readLimit();

  Inputs in;
  in.cond       = readCond();
  in.lowWet     = digitalRead(PIN_LOW) == LOW;    // switch to GND = water present
  in.highWet    = digitalRead(PIN_HIGH) == LOW;
  in.ackPressed = ackFlag || digitalRead(PIN_ACK) == LOW;
  ackFlag = false;

  Outputs out = ctl.step(in, now);

  digitalWrite(PIN_MOTOR, out.motor);
  digitalWrite(PIN_VALVE, out.valve);
  digitalWrite(PIN_GREEN, ctl.condGood() && !out.warn);

  // Alarm pattern: fault = fast beep, rinse = short beep every 2 s.
  bool beep = false;
  if (out.state == State::FAULT) beep = (now / 250) % 2;
  else if (out.state == State::RINSE) beep = (now % 2000) < 150;
  digitalWrite(PIN_RED, out.alarm && ((now / 500) % 2 || out.state == State::FAULT));
  if (beep) tone(PIN_BUZZER, 2000); else noTone(PIN_BUZZER);

  if (out.state != lastState) {
    Serial.printf("[%lu ms] %s -> %s %s | cond %.1f uS/cm, limit %.1f\n",
                  (unsigned long)now, stateText(lastState), stateText(out.state),
                  faultText(out.fault), in.cond, ctl.cfg.condLimit);
    lastState = out.state;
  }

  if (now - lastLcd >= 250) {
    lastLcd = now;
    char l[21];
    snprintf(l, sizeof(l), "Cond %5.1f uS %s", in.cond,
             out.warn ? "HIGH" : "OK");
    lcdLine(0, l);
    snprintf(l, sizeof(l), "Limit %4.1f uS/cm", ctl.cfg.condLimit);
    lcdLine(1, l);
    const char* tank = in.highWet ? "FULL" : (in.lowWet ? "MID" : "LOW");
    snprintf(l, sizeof(l), "Tank %-4s Pump %s", tank, out.motor ? "ON" : "OFF");
    lcdLine(2, l);
    if (out.state == State::FAULT)
      snprintf(l, sizeof(l), "FAULT:%s", faultText(out.fault));
    else
      snprintf(l, sizeof(l), "%-9s Valve %s", out.state == State::RINSE ? "RINSE" : stateText(out.state),
               out.valve ? "OPN" : "CLS");
    lcdLine(3, l);
  }

  delay(20);
}
