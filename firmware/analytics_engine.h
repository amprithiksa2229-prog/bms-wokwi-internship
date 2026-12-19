#pragma once
#include <Arduino.h>
#include <stdint.h>

static constexpr size_t TASK6_HISTORY_CAP = 20;

struct FaultRecord {
  uint32_t timestampMs = 0;
  uint8_t prevState = 0;
  uint8_t newState = 0;
  const char* reason = "";
};

struct AnalyticsSnapshot {
  float riskScore = 0.0f;          // 0 (healthy) .. 100 (critical)
  float healthPct = 100.0f;        // 100 - riskScore (clamped)
  float imbalanceMv = 0.0f;
  uint32_t faultCount = 0;
  uint32_t uptimeSec = 0;
  uint8_t currentState = 0;
  const char* stateLabel = "NOMINAL";
  const char* blynkColor = "#2ECC71";
  const char* recommendation = "HEALTHY: Maintain normal operation; monitor trend lines.";
};

class AnalyticsEngine {
public:
  void begin(uint8_t initialState = 0);
  void recordStateTransition(uint32_t nowMs, uint8_t prevState, uint8_t newState, const char* reason);
  AnalyticsSnapshot compute(uint32_t nowMs,
                            uint8_t currentState,
                            float packSoc,
                            float minCellV,
                            float maxCellV,
                            float recentFaultRatePerMin);

  size_t historyCount() const { return count_; }
  const FaultRecord& historyAt(size_t idxFromOldest) const;
  static const char* stateToLabel(uint8_t s);
  static const char* stateToColor(uint8_t s);

private:
  FaultRecord hist_[TASK6_HISTORY_CAP];
  size_t head_ = 0;
  size_t count_ = 0;
  uint32_t totalFaults_ = 0;
  uint8_t lastState_ = 0;
};
