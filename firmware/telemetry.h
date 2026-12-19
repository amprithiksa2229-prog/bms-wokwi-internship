#pragma once
#include <Arduino.h>
#include <stdint.h>
#include "task5_telemetry_queue.h"
#include "link_manager.h"

class TelemetryEngine {
public:
  void begin();
  void tick(uint32_t nowMs,
            const TelemetryEvent& sample,
            const LinkStatus& link,
            bool (*publishFn)(const TelemetryEvent& ev));

  size_t queueDepth() const { return queue_.depth(); }
  uint32_t droppedEvents() const { return queue_.droppedCount(); }
  const TelemetryEvent& lastDisplayed() const { return lastDisplayed_; }

private:
  OfflineTelemetryQueue queue_;
  EventTelemetryController controller_;
  TelemetryEvent lastDisplayed_{};
  uint32_t lastReplayMs_ = 0;
};
