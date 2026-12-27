// controller.h - control logic for a lab water purification controller.
// Pure C++ (no Arduino calls) so the same logic runs on the ESP32 and in a
// host unit test.
//
// Outputs:
//   motor : feed pump (runs while the tank is filling)
//   valve : product valve into the tank (open only while conductivity is good;
//           when closed, the pump output goes to drain / recirculation)
//   alarm : buzzer + red LED
#pragma once
#include <stdint.h>

struct Settings {
  float    condLimit  = 10.0f;   // uS/cm: above this the water is out of range
  float    condHyst   = 1.0f;    // must fall below (limit - hyst) to count as good again
  uint32_t badDelayMs = 3000;    // reading must stay high this long before acting
  uint32_t rinseMs    = 15000;   // divert-to-drain time before declaring a fault
  uint32_t maxRunMs   = 60000;   // max continuous pump run (stuck float / dry run)
};

struct Inputs {
  float cond;        // conductivity, uS/cm
  bool  lowWet;      // low float switch sees water
  bool  highWet;     // high float switch sees water
  bool  ackPressed;  // fault acknowledge button
};

enum class State : uint8_t { STANDBY, FILLING, RINSE, FAULT };

enum class Fault : uint8_t { NONE, COND_HIGH, PUMP_TIMEOUT, FLOAT_ERROR };

struct Outputs {
  bool  motor;
  bool  valve;
  bool  alarm;   // true = sound alarm
  bool  warn;    // conductivity high but no action yet (display only)
  State state;
  Fault fault;
};

class Controller {
 public:
  Settings cfg;

  Outputs step(const Inputs& in, uint32_t now) {
    // Water quality with hysteresis and a delay before acting.
    if (condGood_) {
      if (in.cond > cfg.condLimit) {
        if (!badTiming_) { badTiming_ = true; badSince_ = now; }
        if (now - badSince_ >= cfg.badDelayMs) condGood_ = false;
      } else {
        badTiming_ = false;
      }
    } else if (in.cond < cfg.condLimit - cfg.condHyst) {
      condGood_ = true;
      badTiming_ = false;
    }

    // High float wet while low float dry is impossible -> sensor fault.
    bool floatError = in.highWet && !in.lowWet;
    if (floatError && state_ != State::FAULT) enterFault(Fault::FLOAT_ERROR);

    switch (state_) {
      case State::STANDBY:
        if (!in.highWet) enter(State::FILLING, now);   // tank not full -> fill
        break;

      case State::FILLING:
        if (in.highWet) { enter(State::STANDBY, now); break; }
        if (now - runSince_ >= cfg.maxRunMs) { enterFault(Fault::PUMP_TIMEOUT); break; }
        if (!condGood_) enter(State::RINSE, now);
        break;

      case State::RINSE:
        if (now - runSince_ >= cfg.maxRunMs) { enterFault(Fault::PUMP_TIMEOUT); break; }
        if (condGood_) { state_ = State::FILLING; break; }   // keep pump run timer
        if (now - stateSince_ >= cfg.rinseMs) enterFault(Fault::COND_HIGH);
        break;

      case State::FAULT:
        // Clear only when the operator acknowledges and the cause is gone.
        if (in.ackPressed && !floatError &&
            (fault_ != Fault::COND_HIGH || condGood_)) {
          fault_ = Fault::NONE;
          state_ = State::STANDBY;
          stateSince_ = now;
        }
        break;
    }

    Outputs o{};
    o.state = state_;
    o.fault = fault_;
    o.motor = (state_ == State::FILLING || state_ == State::RINSE);
    o.valve = (state_ == State::FILLING && condGood_);
    o.alarm = (state_ == State::RINSE || state_ == State::FAULT);
    o.warn  = (in.cond > cfg.condLimit);
    return o;
  }

  bool condGood() const { return condGood_; }

 private:
  State    state_      = State::STANDBY;
  Fault    fault_      = Fault::NONE;
  bool     condGood_   = true;
  bool     badTiming_  = false;
  uint32_t badSince_   = 0;
  uint32_t stateSince_ = 0;
  uint32_t runSince_   = 0;

  void enter(State s, uint32_t now) {
    if (s == State::FILLING && state_ != State::RINSE) runSince_ = now;
    state_ = s;
    stateSince_ = now;
  }
  void enterFault(Fault f) {
    state_ = State::FAULT;
    fault_ = f;
  }
};

inline const char* faultText(Fault f) {
  switch (f) {
    case Fault::COND_HIGH:    return "COND HIGH";
    case Fault::PUMP_TIMEOUT: return "PUMP TIMEOUT";
    case Fault::FLOAT_ERROR:  return "FLOAT ERROR";
    default:                  return "";
  }
}
