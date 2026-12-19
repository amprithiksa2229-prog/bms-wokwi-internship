#include "task5_telemetry_queue.h"
#include <math.h>

bool OfflineTelemetryQueue::push(const TelemetryEvent& ev) {
  if (count_ == TASK5_QUEUE_CAP) {
    tail_ = (tail_ + 1) % TASK5_QUEUE_CAP;
    count_--;
    dropped_++;
  }
  buf_[head_] = ev;
  head_ = (head_ + 1) % TASK5_QUEUE_CAP;
  count_++;
  return true;
}

bool OfflineTelemetryQueue::peek(TelemetryEvent& out) const {
  if (count_ == 0) return false;
  out = buf_[tail_];
  return true;
}

bool OfflineTelemetryQueue::pop(TelemetryEvent& out) {
  if (count_ == 0) return false;
  out = buf_[tail_];
  tail_ = (tail_ + 1) % TASK5_QUEUE_CAP;
  count_--;
  return true;
}

void OfflineTelemetryQueue::clear() {
  head_ = tail_ = count_ = 0;
}

bool EventTelemetryController::shouldEmit(const TelemetryEvent& c, uint32_t nowMs) {
  if (!hasBaseline_) return true;
  if (c.eventType == 2 || c.eventType == 3) return true;
  if (c.faultState != lastSent_.faultState) return true;
  if (c.relayClosed != lastSent_.relayClosed) return true;
  if (c.weakestCell != lastSent_.weakestCell || c.strongestCell != lastSent_.strongestCell) return true;

  for (size_t i = 0; i < TASK5_MAX_CELLS; ++i) {
    if (fabsf(c.cellV[i] - lastSent_.cellV[i]) >= 0.03f) return true;
  }
  if (fabsf(c.packSoc - lastSent_.packSoc) >= 1.0f) return true;
  if (abs((int)c.rssi - (int)lastSent_.rssi) >= 8) return true;
  if (nowMs - lastHeartbeatMs_ >= 30000UL) return true;
  return false;
}

void EventTelemetryController::markEmitted(const TelemetryEvent& sent, uint32_t nowMs) {
  lastSent_ = sent;
  hasBaseline_ = true;
  lastHeartbeatMs_ = nowMs;
}
