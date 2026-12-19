#pragma once
#include <stdint.h>
#include <stddef.h>
#include "bms_engine.h"
#include "TASK2_protection.h"

constexpr uint32_t RELAY_SETTLE_MS        = 150;
constexpr uint32_t RELAY_MISMATCH_ON_MS   = 300;
constexpr uint32_t RELAY_MISMATCH_OFF_MS  = 500;
constexpr uint32_t IMB_WARN_ON_MS         = 500;
constexpr uint32_t IMB_WARN_OFF_MS        = 1000;
constexpr uint32_t COMM_TIMEOUT_MS        = 3000;
constexpr uint32_t DEGRADED_CLEAR_MS      = 5000;
constexpr uint32_t VER_CLEAR_MS           = 3000;
constexpr uint32_t VER_SENSOR_MS          = 2000;
constexpr uint32_t VER_RELAY_MS           = 1500;
constexpr uint32_t VER_BMS_MS             = 1500;
constexpr uint8_t  MAX_VERIFY_ATTEMPTS    = 3;
constexpr uint32_t FAILSAFE_MAX_MS        = 60000;
constexpr uint8_t  FAILSAFE_ENTRY_LIMIT   = 4;
constexpr uint32_t FAILSAFE_WINDOW_MS     = 60000;
constexpr uint8_t  DERATE_NORMAL_PCT      = 100;
constexpr uint8_t  DERATE_DEGRADED_PCT    = 70;
constexpr uint8_t  LOG_RING_SIZE          = 16;

enum class SysState : uint8_t { NORMAL, DEGRADED, FAILSAFE, SHUTDOWN };
enum class SysEvent : uint8_t { MINOR_FAULT, MAJOR_FAULT, CRITICAL_FAULT, CLEARED, VERIFY_PASS, RESET };
enum class Severity : uint8_t { NONE, DEGRADED, FAILSAFE, SHUTDOWN };
enum class FaultSource : uint8_t { NONE, BATTERY, ADC, RELAY, COMM, SYSTEM };
enum class VerifyPhase : uint8_t { WAIT_CLEAR, SENSORS, RELAY, BMS };

enum FaultId : uint8_t {
  FID_NONE = 0,
  FID_CELL_OVERVOLT, FID_CELL_UNDERVOLT, FID_CELL_IMBALANCE_SEVERE, FID_CELL_IMBALANCE_WARN,
  FID_PACK_OVERCURRENT,
  FID_ADC_FROZEN, FID_ADC_RANGE, FID_ADC_JUMP,
  FID_RELAY_STUCK_OPEN, FID_RELAY_STUCK_CLOSED,
  FID_COMM_TIMEOUT,

  FID_VERIFY_FAILED, FID_REPEATED_FAILSAFE, FID_FAILSAFE_TIMEOUT,
  FID_COUNT
};
constexpr uint8_t FID_LAST_DETECTED = FID_COMM_TIMEOUT;

constexpr uint8_t DETAIL_NONE = 0xF0, DETAIL_SYSTEM = 0xFB, DETAIL_LINK = 0xFC,
                  DETAIL_RELAY = 0xFD, DETAIL_LOAD = 0xFE, DETAIL_PACK = 0xFF;

struct Transition { SysState from; SysEvent ev; SysState to; };
extern const Transition TRANSITION_TABLE[];
extern const uint8_t TRANSITION_COUNT;

struct FaultRecord {
  bool     active = false;
  uint16_t count = 0;
  uint32_t firstMs = 0, lastMs = 0;
  uint8_t  detail = DETAIL_NONE;
};

struct TransitionRecord {
  uint32_t t = 0;
  uint16_t seq = 0;
  SysState prev = SysState::NORMAL, next = SysState::NORMAL;
  uint8_t  faultId = FID_NONE, detail = DETAIL_NONE;
};

class FaultMonitor {
public:
  void begin(uint32_t now);
  void heartbeat(uint32_t now) { lastBeat_ = now; }
  void requestReset() { resetReq_ = true; }

  void update(uint32_t now, const ProtectionRelay &prot, const BmsSnapshot &snap,
              bool cmdClosed, bool fbClosed);

  SysState state() const { return state_; }
  bool     permitClosed() const { return state_ == SysState::NORMAL || state_ == SysState::DEGRADED; }
  uint8_t  derate() const;
  uint32_t activeMask() const { return active_; }
  const char *activeText() const;
  const char *causeText() const { return causeBuf_; }
  VerifyPhase phase() const { return phase_; }
  const char *phaseName() const;
  uint8_t  attempts() const { return attempts_; }
  uint32_t transitions() const { return transitions_; }
  const FaultRecord &record(uint8_t id) const { return rec_[id]; }
  uint16_t sourceCount(FaultSource s) const;
  uint8_t  logCount() const { return logN_; }
  const TransitionRecord &logAt(uint8_t i) const;
  void dumpLog() const;
  void printSummary() const;

  static bool nextState(SysState from, SysEvent ev, SysState &to);
  static const char *stateName(SysState s);
  static const char *faultName(uint8_t id);
  static const char *sourceName(FaultSource s);
  static FaultSource sourceOf(uint8_t id);
  static Severity    severityOf(uint8_t id);
  static void detailName(uint8_t d, char *buf, size_t n);

private:
  void collect(uint32_t now, const ProtectionRelay &p, const BmsSnapshot &s, bool cmd, bool fb);
  bool fire(uint32_t now, SysEvent ev, uint8_t fid, uint8_t detail, const char *reason);
  void doTransition(uint32_t now, SysState next, uint8_t fid, uint8_t detail, const char *reason);
  void enterFailsafe(uint32_t now, uint8_t cause, uint8_t detail);
  void runVerification(uint32_t now, bool sevOk, const BmsSnapshot &s);
  void verifyFail(uint32_t now, const char *reason);
  bool adcHealthy() const;
  void noteAdc(uint8_t flags, uint8_t ch);

  SysState state_ = SysState::NORMAL;
  uint32_t stateSince_ = 0, transitions_ = 0, lastBeat_ = 0;
  uint16_t seq_ = 0;
  bool resetReq_ = false;

  uint32_t active_ = 0;
  uint8_t  detailNow_[FID_COUNT] = {0};
  uint8_t  adcDetail_[3] = {DETAIL_NONE, DETAIL_NONE, DETAIL_NONE};
  FaultRecord rec_[FID_COUNT];
  Severity worst_ = Severity::NONE;
  uint8_t  worstId_ = FID_NONE;
  char     causeBuf_[48] = "none";

  Debounce dbImbWarn_, dbStuckOpen_, dbStuckClosed_;
  bool     lastCmd_ = false;
  uint32_t cmdChangedAt_ = 0;

  VerifyPhase phase_ = VerifyPhase::WAIT_CLEAR;
  uint32_t phaseSince_ = 0, waitSince_ = 0, cleanSince_ = 0;
  bool     waitClean_ = false, cleanRun_ = false;
  uint8_t  attempts_ = 0;
  bool     cmd_ = false, fb_ = false;

  uint32_t entryT_[FAILSAFE_ENTRY_LIMIT] = {0};
  uint8_t  entryHead_ = 0, entryN_ = 0;

  TransitionRecord log_[LOG_RING_SIZE];
  uint8_t logHead_ = 0, logN_ = 0;
  const ProtectionRelay *prot_ = nullptr;
};
