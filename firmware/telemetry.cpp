#include "telemetry.h"

void TelemetryEngine::begin() {
  queue_.clear();
  lastReplayMs_ = 0;
}

void TelemetryEngine::tick(uint32_t nowMs,
                          const TelemetryEvent& sample,
                          const LinkStatus& link,
                          bool (*publishFn)(const TelemetryEvent& ev)) {
  TelemetryEvent current = sample;
  current.timestampMs = nowMs;
  current.rssi = link.rssi;

  const bool online = (link.state == LinkState::ONLINE) && link.blynkConnected;

  if (online) {
    if (queue_.depth() > 0 && (nowMs - lastReplayMs_ >= 250UL)) {
      TelemetryEvent queued{};
      if (queue_.peek(queued)) {
        queued.isQueuedReplay = true;
        if (publishFn && publishFn(queued)) {
          queue_.pop(queued);
          lastDisplayed_ = queued;
          lastReplayMs_ = nowMs;
        }
      }
    }

    if (controller_.shouldEmit(current, nowMs)) {
      current.isQueuedReplay = false;
      if (publishFn && publishFn(current)) {
        controller_.markEmitted(current, nowMs);
        lastDisplayed_ = current;
      } else {
        current.isQueuedReplay = true;
        queue_.push(current);
        controller_.markEmitted(current, nowMs);
      }
    }
  } else {
    if (controller_.shouldEmit(current, nowMs)) {
      current.isQueuedReplay = true;
      queue_.push(current);
      controller_.markEmitted(current, nowMs);
    }
  }
}
