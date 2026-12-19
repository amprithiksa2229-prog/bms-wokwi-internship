#pragma once
#include <Arduino.h>
#include "task5_telemetry_queue.h"
#include "task6_analytics_engine.h"
#include "link_manager.h"

#if defined(USE_BLYNK)
  #include <BlynkSimpleEsp32.h>
#endif

namespace CloudGlue {

inline bool isConnected() {
#if defined(USE_BLYNK)
  return Blynk.connected();
#else
  return true;
#endif
}

inline void connectNonBlocking() {
#if defined(USE_BLYNK)
  Blynk.connect(0);
#endif
}

inline void runTick() {
#if defined(USE_BLYNK)
  if (Blynk.connected()) {
    Blynk.run();
  }
#endif
}

inline bool publishTelemetry(const TelemetryEvent& ev, size_t queueDepth, const LinkStatus& link) {
  const char* origin = ev.isQueuedReplay ? "QUEUED" : "LIVE";

#if defined(USE_BLYNK)
  if (!Blynk.connected()) return false;
  for (uint8_t i = 0; i < TASK5_MAX_CELLS; ++i) {
    Blynk.virtualWrite(i, ev.cellV[i]);
  }
  Blynk.virtualWrite(6, ev.weakestCell + 1);
  Blynk.virtualWrite(7, ev.strongestCell + 1);
  Blynk.virtualWrite(8, ev.relayClosed ? 1 : 0);
  Blynk.virtualWrite(9, ev.faultState);
  Blynk.virtualWrite(10, link.rssi);
  Blynk.virtualWrite(11, static_cast<int>(queueDepth));
  Blynk.virtualWrite(12, origin);
#endif

  Serial.printf("[T5 %s] ts=%lu弱C%u/强C%u relay=%d fault=%u rssi=%d(%s) q=%u\n",
                origin,
                static_cast<unsigned long>(ev.timestampMs),
                ev.weakestCell + 1,
                ev.strongestCell + 1,
                ev.relayClosed ? 1 : 0,
                ev.faultState,
                link.rssi,
                link.healthLabel,
                static_cast<unsigned>(queueDepth));
  return true;
}

inline void publishAnalytics(const AnalyticsSnapshot& snap,
                             float packSoc,
                             const AnalyticsEngine& engine) {
  char execBuf[96];
  snprintf(execBuf, sizeof(execBuf), "H:%.0f%% | Up:%lus | F:%lu | %s",
           snap.healthPct,
           static_cast<unsigned long>(snap.uptimeSec),
           static_cast<unsigned long>(snap.faultCount),
           snap.stateLabel);

#if defined(USE_BLYNK)
  if (Blynk.connected()) {
    Blynk.virtualWrite(13, snap.riskScore);
    Blynk.virtualWrite(14, snap.imbalanceMv);
    Blynk.virtualWrite(15, packSoc);
    Blynk.virtualWrite(17, execBuf);
    Blynk.virtualWrite(18, snap.recommendation);
    Blynk.setProperty(17, "color", snap.blynkColor);
    Blynk.setProperty(13, "color", snap.blynkColor);

    if (engine.historyCount() > 0) {
      const FaultRecord& latest = engine.historyAt(engine.historyCount() - 1);
      Blynk.virtualWrite(19, latest.reason);
      Blynk.virtualWrite(20, latest.newState);
    }
  }
#endif

  Serial.printf("[T6] risk=%.1f imb=%.1fmV soc=%.1f%% color=%s | %s | adv=%s\n",
                snap.riskScore,
                snap.imbalanceMv,
                packSoc,
                snap.blynkColor,
                execBuf,
                snap.recommendation);

  if (engine.historyCount() > 0) {
    const FaultRecord& latest = engine.historyAt(engine.historyCount() - 1);
    Serial.printf("[T6 HIST #%u] t=%lus %s -> %s (%s)\n",
                  static_cast<unsigned>(engine.historyCount()),
                  static_cast<unsigned long>(latest.timestampMs / 1000UL),
                  AnalyticsEngine::stateToLabel(latest.prevState),
                  AnalyticsEngine::stateToLabel(latest.newState),
                  latest.reason);
  }
}

} // namespace CloudGlue
