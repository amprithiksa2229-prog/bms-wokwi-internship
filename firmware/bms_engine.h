#pragma once
#include "bms_config.h"

enum class Trend    : uint8_t { STABLE, INCREASING, DECREASING };
enum class BmsState : uint8_t { OK, WARNING, FAULT };

// Everything other tasks (alarms, balancing, dashboard, logging) need.
struct BmsSnapshot {
  uint16_t cell_mV[NUM_CELLS];
  uint8_t  weakest_idx, strongest_idx;
  uint16_t weakest_mV,  strongest_mV;
  uint16_t avg_mV;
  uint16_t imbalance_mV;        // strongest - weakest (instant)
  uint16_t imbalance_avg_mV;    // smoothed (EMA)
  Trend    trend;
  uint8_t  soc_pct;
  uint16_t discharge_mA;
  uint16_t c_rate_x100;         // 100 = 1C
  uint16_t threshold_mV;        // adaptive limit currently in force
  BmsState state;
};

class BmsEngine {
public:
  void init();
  // One analysis pass: O(NUM_CELLS), no dynamic memory.
  void update(const uint16_t *cell_mV, uint16_t discharge_mA);
  const BmsSnapshot &snapshot() const { return snap_; }

private:
  BmsSnapshot snap_{};
  int32_t  ema_x16_ = 0;        // EMA kept in fixed point (x16)
  int16_t  ema_at_last_window_ = 0;
  uint8_t  sample_count_ = 0;
  bool     first_ = true;
};
