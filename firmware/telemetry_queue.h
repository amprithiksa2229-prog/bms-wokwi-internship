#pragma once
#include <Arduino.h>
#include <stdint.h>

static constexpr size_t TASK5_MAX_CELLS = 6;
static constexpr size_t TASK5_QUEUE_CAP = 32;

enum class LinkState : uint8_t {
  DISCONNECTED = 0,
  WIFI_CONNECTING,
  BLYNK_CONNECTING,
  ONLINE,
  BACKOFF
};

struct TelemetryEvent {
  uint32_t timestampMs = 0;
  uint8_t eventType = 0;        // 1=delta, 2=fault_change, 3=relay_change, 4=heartbeat
  float cellV[TASK5_MAX_CELLS] = {0};
  uint8_t weakestCell = 0;
  uint8_t strongestCell = 0;
  float packSoc = 0.0f;
  bool relayClosed = false;
  uint8_t faultState = 0;
  int8_t rssi = -127;
  bool isQueuedReplay = false;
};

class OfflineTelemetryQueue {
public:
  bool push(const TelemetryEvent& ev);
  bool peek(TelemetryEvent& out) const;
  bool pop(TelemetryEvent& out);
  size_t depth() const { return count_; }
  uint32_t droppedCount() const { return dropped_; }
  void clear();

private:
  TelemetryEvent buf_[TASK5_QUEUE_CAP];
  size_t head_ = 0;
  size_t tail_ = 0;
  size_t count_ = 0;
  uint32_t dropped_ = 0;
};

class EventTelemetryController {
public:
  bool shouldEmit(const TelemetryEvent& candidate, uint32_t nowMs);
  void markEmitted(const TelemetryEvent& sent, uint32_t nowMs);

private:
  TelemetryEvent lastSent_{};
  bool hasBaseline_ = false;
  uint32_t lastHeartbeatMs_ = 0;
};
