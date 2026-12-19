#include "task6_analytics_engine.h"
#include <algorithm>

void AnalyticsEngine::begin(uint8_t initialState) {
  head_ = 0;
  count_ = 0;
  totalFaults_ = 0;
  lastState_ = initialState;
}

void AnalyticsEngine::recordStateTransition(uint32_t nowMs, uint8_t prevState,
                                            uint8_t newState, const char* reason) {
  if (prevState == newState) return;

  hist_[head_] = {nowMs, prevState, newState, reason ? reason : "FSM_TRANSITION"};
  head_ = (head_ + 1) % TASK6_HISTORY_CAP;
  if (count_ < TASK6_HISTORY_CAP) count_++;

  if (newState >= 2) {
    totalFaults_++;
  }
  lastState_ = newState;
}

AnalyticsSnapshot AnalyticsEngine::compute(uint32_t nowMs,
                                         uint8_t currentState,
                                         float packSoc,
                                         float minCellV,
                                         float maxCellV,
                                         float recentFaultRatePerMin) {
  AnalyticsSnapshot snap{};
  snap.uptimeSec = nowMs / 1000UL;
  snap.currentState = currentState;
  snap.faultCount = totalFaults_;
  snap.stateLabel = stateToLabel(currentState);
  snap.blynkColor = stateToColor(currentState);

  const float imbalanceV = (maxCellV > minCellV) ? (maxCellV - minCellV) : 0.0f;
  snap.imbalanceMv = imbalanceV * 1000.0f;

  const float imbalanceTerm = std::min(35.0f, (snap.imbalanceMv / 250.0f) * 35.0f);
  const float faultFreqTerm = std::min(35.0f, (recentFaultRatePerMin / 3.0f) * 35.0f);

  float socTerm = 0.0f;
  if (packSoc < 15.0f) {
    socTerm = ((15.0f - packSoc) / 15.0f) * 20.0f;
  } else if (packSoc > 95.0f) {
    socTerm = ((packSoc - 95.0f) / 5.0f) * 10.0f;
  }

  const float stateBonus = (currentState >= 3) ? 15.0f : (currentState == 2 ? 8.0f : 0.0f);

  snap.riskScore = std::min(100.0f, imbalanceTerm + faultFreqTerm + socTerm + stateBonus);
  snap.healthPct = std::max(0.0f, 100.0f - snap.riskScore);

  if (currentState >= 3 || snap.riskScore >= 75.0f) {
    snap.recommendation = "CRITICAL: Keep relay open; inspect cell harness & isolate pack.";
  } else if (snap.imbalanceMv >= 120.0f) {
    snap.recommendation = "HIGH IMBALANCE: Run cell balancing & check weakest cell IR.";
  } else if (recentFaultRatePerMin >= 1.5f) {
    snap.recommendation = "FREQUENT FAULTS: Review load transients & sensor noise thresholds.";
  } else if (packSoc < 20.0f) {
    snap.recommendation = "LOW SoC: Schedule controlled recharge before next duty cycle.";
  } else {
    snap.recommendation = "HEALTHY: Maintain normal operation; monitor trend lines.";
  }

  return snap;
}

const FaultRecord& AnalyticsEngine::historyAt(size_t idxFromOldest) const {
  const size_t start = (count_ == TASK6_HISTORY_CAP) ? head_ : 0;
  const size_t idx = (start + idxFromOldest) % TASK6_HISTORY_CAP;
  return hist_[idx];
}

const char* AnalyticsEngine::stateToLabel(uint8_t s) {
  switch (s) {
    case 0: return "NOMINAL";
    case 1: return "BALANCING";
    case 2: return "WARNING";
    case 3: return "FAULT";
    default: return "LOCKOUT";
  }
}

const char* AnalyticsEngine::stateToColor(uint8_t s) {
  switch (s) {
    case 0: return "#2ECC71";
    case 1: return "#3498DB";
    case 2: return "#F1C40F";
    case 3: return "#E67E22";
    default: return "#E74C3C";
  }
}
