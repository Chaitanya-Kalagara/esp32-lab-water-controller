// Host unit test for controller.h
// Build: g++ -std=c++17 -I.. test_controller.cpp -o test && ./test
#include <cstdio>
#include "controller.h"

static int fails = 0, checks = 0;
#define CHECK(cond, msg) do { checks++; if (!(cond)) { fails++; std::printf("FAIL: %s\n", msg); } } while (0)

static Inputs I(float cond, bool low, bool high, bool ack = false) { return {cond, low, high, ack}; }

int main() {
  // 1. Tank not full at boot -> fill, valve open with good water.
  {
    Controller c; Outputs o = c.step(I(5, true, false), 0);
    CHECK(o.state == State::FILLING && o.motor && o.valve && !o.alarm, "boot fill");
  }
  // 2. High float reached -> standby, everything off; refill when level drops.
  {
    Controller c; c.step(I(5, true, false), 0);
    Outputs o = c.step(I(5, true, true), 1000);
    CHECK(o.state == State::STANDBY && !o.motor && !o.valve, "stop at full");
    o = c.step(I(5, true, false), 2000);
    CHECK(o.state == State::FILLING && o.motor, "refill when level drops");
  }
  // 3. Short conductivity spike under badDelay -> warn only.
  {
    Controller c; c.step(I(5, true, false), 0);
    Outputs o = c.step(I(15, true, false), 1000);
    CHECK(o.state == State::FILLING && o.valve && o.warn, "spike warns only");
    o = c.step(I(15, true, false), 3500);
    CHECK(o.valve, "still open before delay");
    c.step(I(5, true, false), 3600);
    c.step(I(15, true, false), 3700);
    o = c.step(I(15, true, false), 6000);
    CHECK(o.state == State::FILLING, "delay restarts after recovery");
  }
  // 4. Sustained high conductivity -> rinse; hysteresis on recovery.
  {
    Controller c; c.step(I(5, true, false), 0);
    c.step(I(15, true, false), 1000);
    Outputs o = c.step(I(15, true, false), 4100);
    CHECK(o.state == State::RINSE && o.motor && !o.valve && o.alarm, "rinse to drain");
    o = c.step(I(9.5f, true, false), 5000);
    CHECK(o.state == State::RINSE, "hysteresis holds rinse");
    o = c.step(I(8.5f, true, false), 6000);
    CHECK(o.state == State::FILLING && o.valve && !o.alarm, "recover after hysteresis");
  }
  // 5. Rinse too long -> COND_HIGH fault; ack needs good water.
  {
    Controller c; c.step(I(5, true, false), 0);
    c.step(I(20, true, false), 1000);
    c.step(I(20, true, false), 4000);
    Outputs o = c.step(I(20, true, false), 19100);
    CHECK(o.state == State::FAULT && o.fault == Fault::COND_HIGH && !o.motor && !o.valve && o.alarm,
          "cond high fault");
    o = c.step(I(20, true, false, true), 20000);
    CHECK(o.state == State::FAULT, "ack ignored while water bad");
    c.step(I(5, true, false), 21000);
    c.step(I(5, true, false, true), 21100);
    o = c.step(I(5, true, false), 21200);
    CHECK(o.state == State::FILLING, "ack clears, refill");
  }
  // 6. Pump timeout (stuck float).
  {
    Controller c; c.step(I(5, true, false), 0);
    Outputs o = c.step(I(5, true, false), 60000);
    CHECK(o.state == State::FAULT && o.fault == Fault::PUMP_TIMEOUT && !o.motor, "pump timeout");
    o = c.step(I(5, true, false, true), 61000);
    CHECK(o.state == State::STANDBY, "ack clears timeout");
  }
  // 7. Run timer is not reset by a rinse in the middle of a fill.
  {
    Controller c; c.step(I(5, true, false), 0);
    c.step(I(15, true, false), 30000);
    c.step(I(15, true, false), 33100);
    c.step(I(5, true, false), 40000);
    Outputs o = c.step(I(5, true, false), 60000);
    CHECK(o.fault == Fault::PUMP_TIMEOUT, "run timer spans rinse");
  }
  // 8. Float error: high wet, low dry.
  {
    Controller c;
    Outputs o = c.step(I(5, false, true), 0);
    CHECK(o.state == State::FAULT && o.fault == Fault::FLOAT_ERROR && !o.motor, "float error");
    o = c.step(I(5, false, true, true), 100);
    CHECK(o.state == State::FAULT, "float error stays until fixed");
    o = c.step(I(5, true, true, true), 200);
    CHECK(o.state == State::STANDBY, "float error clears");
  }

  std::printf("%s: %d checks, %d failures\n", fails ? "FAILED" : "PASS", checks, fails);
  return fails ? 1 : 0;
}
