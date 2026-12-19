#include "bms_engine.h"

// ---- piecewise-linear lookup helper (integer only) ----
static uint16_t interp(uint16_t x, const uint16_t *xs, const uint16_t *ys, uint8_t n) {
  if (x <= xs[0]) return ys[0];
  if (x >= xs[n - 1]) return ys[n - 1];
  for (uint8_t i = 1; i < n; i++) {
    if (x <= xs[i]) {
      int32_t dx = xs[i] - xs[i - 1];
      int32_t dy = (int32_t)ys[i] - ys[i - 1];
      return (uint16_t)(ys[i - 1] + dy * (int32_t)(x - xs[i - 1]) / dx);
    }
  }
  return ys[n - 1];
}

// Approximate open-circuit voltage (mV) -> SoC (%) for Li-ion
static const uint16_t OCV_mV[]  = {3000,3300,3500,3600,3680,3740,3800,3880,3960,4070,4200};
static const uint16_t OCV_SOC[] = {   0,  10,  20,  30,  40,  50,  60,  70,  80,  90, 100};

// Adaptive base threshold vs SoC: tighter near empty/full, looser mid-curve
static const uint16_t THR_SOC[] = {  0, 20, 50, 80, 100};
static const uint16_t THR_mV[]  = { 30, 40, 60, 50,  35};

// Extra tolerance per 1C of discharge (voltage sag differs between cells)
constexpr uint16_t RATE_ALLOWANCE_mV_PER_C = 20;

void BmsEngine::init() {
  snap_ = BmsSnapshot{};
  ema_x16_ = 0; ema_at_last_window_ = 0; sample_count_ = 0; first_ = true;
}

void BmsEngine::update(const uint16_t *v, uint16_t discharge_mA) {
  BmsSnapshot &s = snap_;
  uint32_t sum = 0;
  uint8_t lo = 0, hi = 0;

  // single pass: copy + sum + min/max
  for (uint8_t i = 0; i < NUM_CELLS; i++) {
    s.cell_mV[i] = v[i];
    sum += v[i];
    if (v[i] < v[lo]) lo = i;
    if (v[i] > v[hi]) hi = i;
  }
  s.weakest_idx = lo;   s.weakest_mV   = v[lo];
  s.strongest_idx = hi; s.strongest_mV = v[hi];
  s.avg_mV = sum / NUM_CELLS;
  s.imbalance_mV = s.strongest_mV - s.weakest_mV;

  // smoothed imbalance: EMA, alpha = 1/4
  if (first_) { ema_x16_ = (int32_t)s.imbalance_mV * 16; ema_at_last_window_ = s.imbalance_mV; first_ = false; }
  else        { ema_x16_ += ((int32_t)s.imbalance_mV * 16 - ema_x16_) / 4; }
  s.imbalance_avg_mV = (uint16_t)(ema_x16_ / 16);

  // trend over a window of samples
  if (++sample_count_ >= TREND_WINDOW) {
    int16_t d = (int16_t)s.imbalance_avg_mV - ema_at_last_window_;
    s.trend = (d > TREND_DEADBAND) ? Trend::INCREASING
            : (d < -TREND_DEADBAND) ? Trend::DECREASING : Trend::STABLE;
    ema_at_last_window_ = s.imbalance_avg_mV;
    sample_count_ = 0;
  }

  // SoC, discharge rate, adaptive threshold
  s.soc_pct = (uint8_t)interp(s.avg_mV, OCV_mV, OCV_SOC, sizeof(OCV_mV) / sizeof(OCV_mV[0]));
  s.discharge_mA = discharge_mA;
  s.c_rate_x100 = (uint16_t)((uint32_t)discharge_mA * 100 / CELL_CAPACITY_mAh);
  uint16_t base = interp(s.soc_pct, THR_SOC, THR_mV, sizeof(THR_SOC) / sizeof(THR_SOC[0]));
  s.threshold_mV = base + (uint16_t)((uint32_t)s.c_rate_x100 * RATE_ALLOWANCE_mV_PER_C / 100);

  // state
  if (s.weakest_mV < CELL_MIN_mV || s.strongest_mV > CELL_MAX_mV || s.imbalance_mV > 2u * s.threshold_mV)
    s.state = BmsState::FAULT;
  else if (s.imbalance_mV > s.threshold_mV)
    s.state = BmsState::WARNING;
  else
    s.state = BmsState::OK;
}
