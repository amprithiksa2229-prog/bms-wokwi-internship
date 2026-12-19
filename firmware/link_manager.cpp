#include "link_manager.h"
#include <WiFi.h>

void LinkManager::begin(const char* ssid, const char* password, const char* blynkAuth) {
  ssid_ = ssid;
  password_ = password;
  blynkAuth_ = blynkAuth;
  simOutage_ = false;
  status_.state = LinkState::DISCONNECTED;
  status_.wifiConnected = false;
  status_.blynkConnected = false;
  status_.rssi = -127;
  status_.healthLabel = "OFFLINE";
  stateTimerMs_ = millis();
  backoffMs_ = 2000;
}

void LinkManager::tick(uint32_t nowMs, bool blynkConnectedNow, void (*triggerBlynkConnect)()) {
  if (simOutage_) {
    if (status_.state != LinkState::BACKOFF) {
      status_.state = LinkState::BACKOFF;
      status_.lastTransitionMs = nowMs;
    }
    status_.wifiConnected = false;
    status_.blynkConnected = false;
    status_.rssi = -127;
    status_.healthLabel = "OFFLINE";
    return;
  }

  switch (status_.state) {
    case LinkState::DISCONNECTED:
      WiFi.mode(WIFI_STA);
      WiFi.disconnect(false, false);
      if (ssid_ && ssid_[0] != '\0') {
        WiFi.begin(ssid_, password_);
      }
      stateTimerMs_ = nowMs;
      status_.lastTransitionMs = nowMs;
      status_.state = LinkState::WIFI_CONNECTING;
      break;

    case LinkState::WIFI_CONNECTING:
      if (WiFi.status() == WL_CONNECTED) {
        backoffMs_ = 2000;
        stateTimerMs_ = nowMs;
        status_.lastTransitionMs = nowMs;
        status_.state = LinkState::BLYNK_CONNECTING;
      } else if (nowMs - stateTimerMs_ >= 10000UL) {
        stateTimerMs_ = nowMs;
        status_.lastTransitionMs = nowMs;
        status_.state = LinkState::BACKOFF;
      }
      break;

    case LinkState::BLYNK_CONNECTING:
      if (WiFi.status() != WL_CONNECTED) {
        stateTimerMs_ = nowMs;
        status_.lastTransitionMs = nowMs;
        status_.state = LinkState::BACKOFF;
      } else if (blynkConnectedNow) {
        status_.lastTransitionMs = nowMs;
        status_.state = LinkState::ONLINE;
      } else if (triggerBlynkConnect && (nowMs - lastBlynkAttemptMs_ >= 5000UL)) {
        lastBlynkAttemptMs_ = nowMs;
        triggerBlynkConnect();
      }
      break;

    case LinkState::BACKOFF:
      if (nowMs - stateTimerMs_ >= backoffMs_) {
        backoffMs_ = (backoffMs_ * 2U < 30000UL) ? (backoffMs_ * 2U) : 30000UL;
        stateTimerMs_ = nowMs;
        status_.lastTransitionMs = nowMs;
        status_.state = LinkState::DISCONNECTED;
      }
      break;

    case LinkState::ONLINE:
      if (WiFi.status() != WL_CONNECTED || !blynkConnectedNow) {
        stateTimerMs_ = nowMs;
        status_.lastTransitionMs = nowMs;
        status_.state = LinkState::BACKOFF;
      }
      break;
  }

  status_.wifiConnected = (WiFi.status() == WL_CONNECTED);
  status_.blynkConnected = status_.wifiConnected && blynkConnectedNow;
  status_.rssi = status_.wifiConnected ? static_cast<int8_t>(WiFi.RSSI()) : -127;
  status_.healthLabel = rssiToHealth(status_.wifiConnected, status_.rssi);
}

const char* LinkManager::stateName() const {
  switch (status_.state) {
    case LinkState::DISCONNECTED:    return "DISCONNECTED";
    case LinkState::WIFI_CONNECTING: return "WIFI_CONNECTING";
    case LinkState::BLYNK_CONNECTING:return "BLYNK_CONNECTING";
    case LinkState::ONLINE:            return "ONLINE";
    case LinkState::BACKOFF:           return "BACKOFF";
    default:                           return "UNKNOWN";
  }
}

const char* LinkManager::rssiToHealth(bool connected, int8_t rssi) {
  if (!connected) return "OFFLINE";
  if (rssi >= -60) return "EXCELLENT";
  if (rssi >= -70) return "GOOD";
  if (rssi >= -80) return "FAIR";
  return "WEAK";
}
