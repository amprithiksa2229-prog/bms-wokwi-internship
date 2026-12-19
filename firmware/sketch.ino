#include <Arduino.h>
#include "link_manager.h"
#include "telemetry.h"
#include "task6_analytics_engine.h"
#include "cloud_glue.h"

#define TASK6_DEMO_SCENARIOS 1

static LinkManager linkMgr;
static TelemetryEngine telemetryEngine;
static AnalyticsEngine analyticsEngine;

static size_t gQueueDepth = 0;
static LinkStatus gLinkStatus{};
static uint8_t gPrevFaultState = 0;
static uint32_t gLastAnalyticsMs = 0;
static uint32_t gFaultTimestamps[16] = {0};
static size_t gFaultTsCount = 0;
static bool gManualFault = false;

static bool publishBridge(const TelemetryEvent& ev) {
  return CloudGlue::publishTelemetry(ev, gQueueDepth, gLinkStatus);
}

static void recordFaultEvent(uint32_t nowMs) {
  if (gFaultTsCount < 16) {
    gFaultTimestamps[gFaultTsCount++] = nowMs;
  } else {
    for (size_t i = 1; i < 16; ++i) gFaultTimestamps[i - 1] = gFaultTimestamps[i];
    gFaultTimestamps[15] = nowMs;
  }
}

static float faultRatePerMin(uint32_t nowMs) {
  uint32_t recent = 0;
  for (size_t i = 0; i < gFaultTsCount; ++i) {
    if (nowMs - gFaultTimestamps[i] <= 60000UL) recent++;
  }
  return static_cast<float>(recent);
}

static TelemetryEvent buildDemoSample(uint32_t nowMs, float& minV, float& maxV) {
  TelemetryEvent ev{};
  ev.timestampMs = nowMs;
  ev.eventType = 1;
  ev.packSoc = 72.0f;
  ev.relayClosed = true;
  ev.faultState = 0;

  for (uint8_t i = 0; i < TASK5_MAX_CELLS; ++i) {
    ev.cellV[i] = 3.68f;
  }

#if TASK6_DEMO_SCENARIOS
  if (nowMs >= 8000UL && nowMs < 16000UL) {
    ev.cellV[1] = 3.50f;
    ev.faultState = 2; // WARNING
    ev.eventType = 2;
  } else if (nowMs >= 16000UL && nowMs < 26000UL) {
    ev.cellV[1] = 3.10f;
    ev.faultState = 3; // FAULT
    ev.relayClosed = false;
    ev.eventType = 2;
  } else if (nowMs >= 26000UL && nowMs < 34000UL) {
    ev.cellV[1] = 3.66f;
    ev.faultState = 1; // BALANCING
    ev.relayClosed = true;
    ev.eventType = 3;
  } else if (nowMs >= 34000UL) {
    ev.cellV[1] = 3.68f;
    ev.faultState = 0; // NOMINAL
    ev.relayClosed = true;
    ev.eventType = 3;
  }
#endif

  if (gManualFault) {
    ev.cellV[2] = 3.02f;
    ev.faultState = 4; // LOCKOUT
    ev.relayClosed = false;
    ev.eventType = 2;
  }

  minV = 99.0f;
  maxV = 0.0f;
  for (uint8_t i = 0; i < TASK5_MAX_CELLS; ++i) {
    if (ev.cellV[i] < minV) { minV = ev.cellV[i]; ev.weakestCell = i; }
    if (ev.cellV[i] > maxV) { maxV = ev.cellV[i]; ev.strongestCell = i; }
  }
  return ev;
}

void setup() {
  Serial.begin(115200);
  linkMgr.begin("Wokwi-GUEST", "", "");
  telemetryEngine.begin();
  analyticsEngine.begin(0);
  Serial.println("TASK 6 READY: 'f' = toggle LOCKOUT, 'o' = outage, 'r' = restore");
}

void loop() {
  const uint32_t nowMs = millis();

  if (Serial.available()) {
    char cmd = static_cast<char>(Serial.read());
    if (cmd == 'o') linkMgr.setSimulatedOutage(true);
    if (cmd == 'r') linkMgr.setSimulatedOutage(false);
    if (cmd == 'f') gManualFault = !gManualFault;
  }

  linkMgr.tick(nowMs, !linkMgr.isSimulatedOutage(), CloudGlue::connectNonBlocking);
  CloudGlue::runTick();
  gLinkStatus = linkMgr.status();

  float minV = 3.68f, maxV = 3.68f;
  TelemetryEvent sample = buildDemoSample(nowMs, minV, maxV);

  if (sample.faultState != gPrevFaultState) {
    const char* reason = (sample.faultState == 2) ? "CELL_IMBALANCE_WARN" :
                         (sample.faultState == 3) ? "CELL_UV_FAULT" :
                         (sample.faultState == 4) ? "PACK_LOCKOUT" :
                         (sample.faultState == 1) ? "BALANCE_ACTIVE" : "RECOVERY_OK";
    analyticsEngine.recordStateTransition(nowMs, gPrevFaultState, sample.faultState, reason);
    if (sample.faultState >= 2) recordFaultEvent(nowMs);
    gPrevFaultState = sample.faultState;
  }

  gQueueDepth = telemetryEngine.queueDepth();
  telemetryEngine.tick(nowMs, sample, gLinkStatus, publishBridge);

  if (nowMs - gLastAnalyticsMs >= 2000UL) {
    gLastAnalyticsMs = nowMs;
    const AnalyticsSnapshot snap = analyticsEngine.compute(
        nowMs, sample.faultState, sample.packSoc, minV, maxV, faultRatePerMin(nowMs));
    CloudGlue::publishAnalytics(snap, sample.packSoc, analyticsEngine);
  }
}
