#pragma once
#include <Arduino.h>
#include <stdint.h>
#include "task5_telemetry_queue.h"

struct LinkStatus {
  LinkState state = LinkState::DISCONNECTED;
  bool wifiConnected = false;
  bool blynkConnected = false;
  int8_t rssi = -127;
  const char* healthLabel = "OFFLINE";
  uint32_t lastTransitionMs = 0;
};

class LinkManager {
public:
  void begin(const char* ssid, const char* password, const char* blynkAuth);
  void tick(uint32_t nowMs, bool blynkConnectedNow, void (*triggerBlynkConnect)());
  void setSimulatedOutage(bool outage) { simOutage_ = outage; }
  bool isSimulatedOutage() const { return simOutage_; }
  LinkStatus status() const { return status_; }
  const char* stateName() const;

private:
  const char* ssid_ = nullptr;
  const char* password_ = nullptr;
  const char* blynkAuth_ = nullptr;

  bool simOutage_ = false;
  LinkStatus status_{};
  uint32_t stateTimerMs_ = 0;
  uint32_t backoffMs_ = 2000;
  uint32_t lastBlynkAttemptMs_ = 0;

  static const char* rssiToHealth(bool connected, int8_t rssi);
};
