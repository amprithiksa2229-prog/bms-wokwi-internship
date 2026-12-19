#pragma once
#include <stdint.h>
#include "bms_engine.h"

constexpr uint32_t SAMPLE_MS       = 100;
constexpr uint32_t DEBOUNCE_ON_MS  = 300;
constexpr uint32_t DEBOUNCE_OFF_MS = 500;
constexpr uint32_t CLEAR_HOLD_MS   = 2000;
constexpr uint32_t REARM_MS        = 1000;
constexpr uint32_t PROBATION_MS    = 3000;

constexpr uint16_t OV_TRIP_mV = 4150, OV_CLEAR_mV = 4080;
constexpr uint16_t UV_TRIP_mV = 3100, UV_CLEAR_mV = 3200;
constexpr uint16_t OC_TRIP_mA = 3500, OC_CLEAR_mA = 3000;

constexpr uint8_t  SENSOR_WIN        = 10;
constexpr uint8_t  CONFIRM_SAMPLES   = 3;
constexpr uint8_t  SPIKE_LIMIT       = 3;
constexpr uint8_t  SPIKE_CAP         = 5;
constexpr uint8_t  SPIKE_DECAY_SAMPLES = 10;
constexpr uint16_t CELL_RANGE_LO = 2500, CELL_RANGE_HI = 4600;
constexpr uint16_t CELL_MAX_STEP = 80,   CELL_NOISE_BAND = 15;
constexpr uint16_t LOAD_RANGE_LO = 0,    LOAD_RANGE_HI = 6000;
constexpr uint16_t LOAD_MAX_STEP = 600,  LOAD_NOISE_BAND = 60;

enum class RelayState : uint8_t { NORMAL, WARNING, TRIPPED, RECOVERY };

enum FaultBit : uint8_t {
  FAULT_OV = 1, FAULT_UV = 2, FAULT_IMB = 4, FAULT_OC = 8,
  FAULT_RANGE = 16, FAULT_JUMP = 32, FAULT_FROZEN = 64
};
constexpr uint8_t NUM_FAULT_BITS = 7;

enum SensorFlag  : uint8_t { SENSOR_RANGE = 1, SENSOR_JUMP = 2, SENSOR_FROZEN = 4 };
enum SensorEvent : uint8_t { EV_NONE = 0, EV_SPIKE = 1, EV_STEP = 2 };

const char *faultNames(uint8_t mask);
const char *relayStateName(RelayState s);

struct Debounce {
  bool out = false, pending = false;
  uint32_t since = 0;
  bool update(bool in, uint32_t now, uint32_t onMs, uint32_t offMs) {
    if (in == out) { pending = false; return out; }
    if (!pending) { pending = true; since = now; }
    if (now - since >= (in ? onMs : offMs)) { out = in; pending = false; }
    return out;
  }
};

struct Hysteresis {
  bool active = false;
  bool updateHigh(int32_t v, int32_t trip, int32_t clear) {
    if (!active && v > trip) active = true;
    else if (active && v < clear) active = false;
    return active;
  }
  bool updateLow(int32_t v, int32_t trip, int32_t clear) {
    if (!active && v < trip) active = true;
    else if (active && v > clear) active = false;
    return active;
  }
};

class SensorChannel {
public:
  void configure(const char *name, uint16_t lo, uint16_t hi, uint16_t maxStep, uint16_t band);
  uint16_t feed(uint16_t raw);
  uint8_t  flags() const { return flags_; }
  uint8_t  event() const { return event_; }
  const char *name() const { return name_; }
  uint16_t mean() const;
  uint16_t spread() const;
private:
  char     name_[8] = "?";
  uint16_t lo_ = 0, hi_ = 0, maxStep_ = 0, band_ = 0;
  uint16_t raw_[SENSOR_WIN] = {0};
  uint8_t  head_ = 0, n_ = 0;
  uint16_t good_ = 0, cand_ = 0;
  uint8_t  candN_ = 0, spikeScore_ = 0, decayTick_ = 0;
  uint8_t  flags_ = 0, event_ = EV_NONE;
  bool     init_ = false;
};

class ProtectionRelay {
public:
  void init(uint32_t now);

  void process(const uint16_t *rawCells, uint16_t rawLoad, uint32_t now, BmsEngine &bms);

  RelayState state() const { return state_; }
  bool       relayClosed() const { return relayClosed_; }
  uint8_t    faults() const { return faults_; }
  uint32_t   transitions() const { return transitions_; }
  uint16_t   trips() const { return trips_; }
  void       printSensorAlerts() const;
  const SensorChannel &cellChannel(uint8_t i) const { return cells_[i]; }
  const SensorChannel &loadChannel() const { return load_; }

private:
  void evaluate(const BmsSnapshot &s, uint8_t sensorFlags, uint32_t now);
  void transition(RelayState to, uint32_t now, const char *reason);

  SensorChannel cells_[NUM_CELLS];
  SensorChannel load_;
  Hysteresis hOV_, hUV_, hIMB_, hOC_;
  Debounce   db_[NUM_FAULT_BITS];
  Debounce   dbWarn_;
  RelayState state_ = RelayState::TRIPPED;
  bool       relayClosed_ = false;
  uint8_t    faults_ = 0;
  uint8_t    recoveryStep_ = 0;
  uint32_t   stateSince_ = 0, clearSince_ = 0, transitions_ = 0;
  uint16_t   trips_ = 0;
  bool       clearTimerRunning_ = false;
};
