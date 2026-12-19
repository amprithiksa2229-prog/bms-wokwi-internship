#include <Arduino.h>
#include <stdio.h>
#include "TASK2_protection.h"

static inline uint16_t absDiff(uint16_t a, uint16_t b) { return a > b ? a - b : b - a; }

static const char *FAULT_LABEL[NUM_FAULT_BITS] = {
  "OVERVOLT", "UNDERVOLT", "IMBALANCE", "OVERCURRENT",
  "SENSOR-RANGE", "SENSOR-JUMP", "SENSOR-FROZEN"
};

const char *faultNames(uint8_t mask) {
  static char buf[128];
  if (!mask) return "none";
  size_t len = 0;
  buf[0] = 0;
  for (uint8_t b = 0; b < NUM_FAULT_BITS; b++) {
    if (mask & (1u << b)) {
      len += snprintf(buf + len, sizeof(buf) - len, "%s%s", len ? "+" : "", FAULT_LABEL[b]);
    }
  }
  return buf;
}

const char *relayStateName(RelayState s) {
  switch (s) {
    case RelayState::NORMAL:   return "NORMAL";
    case RelayState::WARNING:  return "WARNING";
    case RelayState::TRIPPED:  return "TRIPPED";
    default:                   return "RECOVERY";
  }
}

void SensorChannel::configure(const char *name, uint16_t lo, uint16_t hi,
                              uint16_t maxStep, uint16_t band) {
  snprintf(name_, sizeof(name_), "%s", name);
  lo_ = lo; hi_ = hi; maxStep_ = maxStep; band_ = band;
}

uint16_t SensorChannel::spread() const {
  if (n_ == 0) return 0;
  uint16_t mn = raw_[0], mx = raw_[0];
  for (uint8_t i = 1; i < n_; i++) {
    if (raw_[i] < mn) mn = raw_[i];
    if (raw_[i] > mx) mx = raw_[i];
  }
  return mx - mn;
}

uint16_t SensorChannel::mean() const {
  if (n_ == 0) return 0;
  uint32_t s = 0;
  for (uint8_t i = 0; i < n_; i++) s += raw_[i];
  return (uint16_t)(s / n_);
}

uint16_t SensorChannel::feed(uint16_t raw) {
  flags_ = 0;
  event_ = EV_NONE;

  if (raw < lo_ || raw > hi_) {
    flags_ |= SENSOR_RANGE;
    return good_;
  }

  raw_[head_] = raw;
  head_ = (head_ + 1) % SENSOR_WIN;
  if (n_ < SENSOR_WIN) n_++;

  if (!init_) { good_ = raw; init_ = true; return good_; }

  if (n_ == SENSOR_WIN && spread() == 0) flags_ |= SENSOR_FROZEN;

  if (candN_ > 0) {
    if (absDiff(raw, cand_) <= band_) {
      if (++candN_ >= CONFIRM_SAMPLES) {
        good_ = raw; candN_ = 0; event_ = EV_STEP;
      }
    } else if (absDiff(raw, good_) <= maxStep_) {
      good_ = raw; candN_ = 0; event_ = EV_SPIKE;
      if (spikeScore_ < SPIKE_CAP) spikeScore_++;
    } else {
      cand_ = raw; candN_ = 1;
    }
  } else if (absDiff(raw, good_) > maxStep_) {
    cand_ = raw; candN_ = 1;
  } else {
    good_ = raw;
  }

  if (++decayTick_ >= SPIKE_DECAY_SAMPLES) {
    decayTick_ = 0;
    if (spikeScore_ > 0) spikeScore_--;
  }
  if (spikeScore_ >= SPIKE_LIMIT) flags_ |= SENSOR_JUMP;

  return good_;
}

void ProtectionRelay::init(uint32_t now) {
  char nm[8];
  for (uint8_t i = 0; i < NUM_CELLS; i++) {
    snprintf(nm, sizeof(nm), "C%u", (unsigned)(i + 1));
    cells_[i].configure(nm, CELL_RANGE_LO, CELL_RANGE_HI, CELL_MAX_STEP, CELL_NOISE_BAND);
  }
  load_.configure("LOAD", LOAD_RANGE_LO, LOAD_RANGE_HI, LOAD_MAX_STEP, LOAD_NOISE_BAND);

  state_ = RelayState::TRIPPED;
  relayClosed_ = false;
  stateSince_ = now;
  clearTimerRunning_ = false;
  transitions_ = 0;
  trips_ = 0;
  Serial.printf("[%8lu ms] POWER-ON | safe start, relay OPEN, waiting for healthy readings\n",
                (unsigned long)now);
}

void ProtectionRelay::transition(RelayState to, uint32_t now, const char *reason) {
  Serial.printf("[%8lu ms] STATE %s -> %s | %s\n", (unsigned long)now,
                relayStateName(state_), relayStateName(to), reason);
  state_ = to;
  stateSince_ = now;
  transitions_++;
  switch (to) {
    case RelayState::TRIPPED:
      trips_++; relayClosed_ = false; clearTimerRunning_ = false; break;
    case RelayState::RECOVERY:
      recoveryStep_ = 0; relayClosed_ = false; break;
    default:
      relayClosed_ = true; break;
  }
}

void ProtectionRelay::process(const uint16_t *rawCells, uint16_t rawLoad,
                              uint32_t now, BmsEngine &bms) {
  uint16_t clean[NUM_CELLS];
  uint8_t sensorFlags = 0, spikes = 0, steps = 0;
  const char *firstSpike = nullptr, *firstStep = nullptr;

  for (uint8_t i = 0; i < NUM_CELLS; i++) {
    clean[i] = cells_[i].feed(rawCells[i]);
    sensorFlags |= cells_[i].flags();
    if (cells_[i].event() == EV_SPIKE) { if (!spikes) firstSpike = cells_[i].name(); spikes++; }
    if (cells_[i].event() == EV_STEP)  { if (!steps)  firstStep  = cells_[i].name(); steps++; }
  }
  uint16_t cleanLoad = load_.feed(rawLoad);
  sensorFlags |= load_.flags();
  if (load_.event() == EV_SPIKE) { if (!spikes) firstSpike = load_.name(); spikes++; }
  if (load_.event() == EV_STEP)  { if (!steps)  firstStep  = load_.name(); steps++; }

  if (spikes) Serial.printf("[%8lu ms] FILTER noise spike rejected on %u channel(s), first: %s\n",
                            (unsigned long)now, spikes, firstSpike);
  if (steps)  Serial.printf("[%8lu ms] FILTER genuine step accepted on %u channel(s), first: %s\n",
                            (unsigned long)now, steps, firstStep);

  bms.update(clean, cleanLoad);
  evaluate(bms.snapshot(), sensorFlags, now);
}

void ProtectionRelay::evaluate(const BmsSnapshot &s, uint8_t sensorFlags, uint32_t now) {

  uint8_t raw = 0;
  if (hOV_.updateHigh(s.strongest_mV, OV_TRIP_mV, OV_CLEAR_mV))   raw |= FAULT_OV;
  if (hUV_.updateLow (s.weakest_mV,   UV_TRIP_mV, UV_CLEAR_mV))   raw |= FAULT_UV;
  if (hIMB_.updateHigh(s.imbalance_mV, 2 * (int32_t)s.threshold_mV,
                       (3 * (int32_t)s.threshold_mV) / 2))        raw |= FAULT_IMB;
  if (hOC_.updateHigh(s.discharge_mA, OC_TRIP_mA, OC_CLEAR_mA))   raw |= FAULT_OC;
  raw |= (uint8_t)(sensorFlags << 4);

  uint8_t newMask = 0;
  bool anyPending = false;
  for (uint8_t b = 0; b < NUM_FAULT_BITS; b++) {
    if (db_[b].update(raw & (1u << b), now, DEBOUNCE_ON_MS, DEBOUNCE_OFF_MS)) newMask |= (1u << b);
    if (db_[b].pending) anyPending = true;
  }
  uint8_t changed = newMask ^ faults_;
  for (uint8_t b = 0; b < NUM_FAULT_BITS; b++) {
    if (changed & (1u << b)) {
      Serial.printf("[%8lu ms] FAULT %s %s\n", (unsigned long)now,
                    (newMask & (1u << b)) ? "SET  " : "CLEAR", FAULT_LABEL[b]);
    }
  }
  faults_ = newMask;

  bool warn = dbWarn_.update(s.state != BmsState::OK || anyPending, now,
                             DEBOUNCE_ON_MS, DEBOUNCE_OFF_MS);

  switch (state_) {
    case RelayState::NORMAL:
      if (faults_)      transition(RelayState::TRIPPED, now, faultNames(faults_));
      else if (warn)    transition(RelayState::WARNING, now, "imbalance/anomaly above limit");
      break;

    case RelayState::WARNING:
      if (faults_)      transition(RelayState::TRIPPED, now, faultNames(faults_));
      else if (!warn)   transition(RelayState::NORMAL, now, "readings back inside limits");
      break;

    case RelayState::TRIPPED:
      if (faults_) {
        clearTimerRunning_ = false;
      } else if (!clearTimerRunning_) {
        clearTimerRunning_ = true; clearSince_ = now;
      } else if (now - clearSince_ >= CLEAR_HOLD_MS) {
        transition(RelayState::RECOVERY, now, "fault-free hold time met, starting recovery");
      }
      break;

    case RelayState::RECOVERY:
      if (faults_) {
        transition(RelayState::TRIPPED, now, "fault returned during recovery");
      } else if (recoveryStep_ == 0 && now - stateSince_ >= REARM_MS) {
        recoveryStep_ = 1;
        relayClosed_ = true;
        Serial.printf("[%8lu ms] RECOVERY step 1 done | relay CLOSED, probation started\n",
                      (unsigned long)now);
      } else if (recoveryStep_ == 1 && now - stateSince_ >= REARM_MS + PROBATION_MS) {
        transition(RelayState::NORMAL, now, "probation passed, normal operation");
      }
      break;
  }
}

void ProtectionRelay::printSensorAlerts() const {
  bool any = false;
  Serial.printf("Sensor alerts: ");
  auto show = [&](const SensorChannel &c) {
    if (c.flags()) {
      Serial.printf("%s:%s%s%s ", c.name(),
                    (c.flags() & SENSOR_RANGE) ? "RANGE " : "",
                    (c.flags() & SENSOR_JUMP) ? "JUMP " : "",
                    (c.flags() & SENSOR_FROZEN) ? "FROZEN " : "");
      any = true;
    }
  };
  for (uint8_t i = 0; i < NUM_CELLS; i++) show(cells_[i]);
  show(load_);
  Serial.printf("%s\n", any ? "" : "none");
}
