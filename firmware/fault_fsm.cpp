#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include "fault_fsm.h"

struct FaultInfo { const char *name; FaultSource src; Severity sev; };
static const FaultInfo FAULT_TABLE[FID_COUNT] = {
  {"NONE",                  FaultSource::NONE,    Severity::NONE},
  {"CELL_OVERVOLT",         FaultSource::BATTERY, Severity::FAILSAFE},
  {"CELL_UNDERVOLT",        FaultSource::BATTERY, Severity::FAILSAFE},
  {"CELL_IMBALANCE_SEVERE", FaultSource::BATTERY, Severity::FAILSAFE},
  {"CELL_IMBALANCE_WARN",   FaultSource::BATTERY, Severity::DEGRADED},
  {"PACK_OVERCURRENT",      FaultSource::BATTERY, Severity::FAILSAFE},
  {"ADC_FROZEN",            FaultSource::ADC,     Severity::FAILSAFE},
  {"ADC_RANGE",             FaultSource::ADC,     Severity::FAILSAFE},
  {"ADC_JUMP",              FaultSource::ADC,     Severity::FAILSAFE},
  {"RELAY_STUCK_OPEN",      FaultSource::RELAY,   Severity::FAILSAFE},
  {"RELAY_STUCK_CLOSED",    FaultSource::RELAY,   Severity::SHUTDOWN},
  {"COMM_TIMEOUT",          FaultSource::COMM,    Severity::DEGRADED},
  {"VERIFY_FAILED",         FaultSource::SYSTEM,  Severity::SHUTDOWN},
  {"REPEATED_FAILSAFE",     FaultSource::SYSTEM,  Severity::SHUTDOWN},
  {"FAILSAFE_TIMEOUT",      FaultSource::SYSTEM,  Severity::SHUTDOWN},
};

const Transition TRANSITION_TABLE[] = {
  {SysState::NORMAL,   SysEvent::MINOR_FAULT,    SysState::DEGRADED},
  {SysState::NORMAL,   SysEvent::MAJOR_FAULT,    SysState::FAILSAFE},
  {SysState::NORMAL,   SysEvent::CRITICAL_FAULT, SysState::SHUTDOWN},
  {SysState::DEGRADED, SysEvent::MAJOR_FAULT,    SysState::FAILSAFE},
  {SysState::DEGRADED, SysEvent::CRITICAL_FAULT, SysState::SHUTDOWN},
  {SysState::DEGRADED, SysEvent::CLEARED,        SysState::NORMAL},
  {SysState::FAILSAFE, SysEvent::CRITICAL_FAULT, SysState::SHUTDOWN},
  {SysState::FAILSAFE, SysEvent::VERIFY_PASS,    SysState::DEGRADED},
  {SysState::SHUTDOWN, SysEvent::RESET,          SysState::FAILSAFE},
};
const uint8_t TRANSITION_COUNT = sizeof(TRANSITION_TABLE) / sizeof(TRANSITION_TABLE[0]);

bool FaultMonitor::nextState(SysState from, SysEvent ev, SysState &to) {
  for (uint8_t i = 0; i < TRANSITION_COUNT; i++) {
    if (TRANSITION_TABLE[i].from == from && TRANSITION_TABLE[i].ev == ev) { to = TRANSITION_TABLE[i].to; return true; }
  }
  return false;
}

const char *FaultMonitor::stateName(SysState s) {
  switch (s) {
    case SysState::NORMAL:   return "NORMAL";
    case SysState::DEGRADED: return "DEGRADED";
    case SysState::FAILSAFE: return "FAILSAFE";
    default:                 return "SHUTDOWN";
  }
}
const char *FaultMonitor::faultName(uint8_t id) { return id < FID_COUNT ? FAULT_TABLE[id].name : "?"; }
FaultSource FaultMonitor::sourceOf(uint8_t id) { return id < FID_COUNT ? FAULT_TABLE[id].src : FaultSource::NONE; }
Severity    FaultMonitor::severityOf(uint8_t id) { return id < FID_COUNT ? FAULT_TABLE[id].sev : Severity::NONE; }
const char *FaultMonitor::sourceName(FaultSource s) {
  switch (s) {
    case FaultSource::BATTERY: return "BATTERY";
    case FaultSource::ADC:     return "ADC";
    case FaultSource::RELAY:   return "RELAY";
    case FaultSource::COMM:    return "COMM";
    case FaultSource::SYSTEM:  return "SYSTEM";
    default:                   return "NONE";
  }
}
const char *FaultMonitor::phaseName() const {
  switch (phase_) {
    case VerifyPhase::WAIT_CLEAR: return "WAIT";
    case VerifyPhase::SENSORS:    return "SENSORS";
    case VerifyPhase::RELAY:      return "RELAY";
    default:                      return "BMS";
  }
}
void FaultMonitor::detailName(uint8_t d, char *buf, size_t n) {
  if (d < NUM_CELLS) snprintf(buf, n, "C%u", (unsigned)(d + 1));
  else if (d == DETAIL_LOAD)   snprintf(buf, n, "LOAD");
  else if (d == DETAIL_PACK)   snprintf(buf, n, "PACK");
  else if (d == DETAIL_RELAY)  snprintf(buf, n, "RELAY");
  else if (d == DETAIL_LINK)   snprintf(buf, n, "LINK");
  else if (d == DETAIL_SYSTEM) snprintf(buf, n, "SYSTEM");
  else snprintf(buf, n, "-");
}

uint8_t FaultMonitor::derate() const {
  switch (state_) {
    case SysState::NORMAL:   return DERATE_NORMAL_PCT;
    case SysState::DEGRADED: return DERATE_DEGRADED_PCT;
    default:                 return 0;
  }
}

const char *FaultMonitor::activeText() const {
  static char buf[128];
  size_t len = 0; buf[0] = 0;
  char dn[10];
  for (uint8_t id = 1; id <= FID_LAST_DETECTED; id++) {
    if (active_ & (1UL << id)) {
      detailName(detailNow_[id], dn, sizeof(dn));
      len += snprintf(buf + len, sizeof(buf) - len, "%s%s@%s", len ? "," : "", FAULT_TABLE[id].name, dn);
      if (len >= sizeof(buf)) break;
    }
  }
  return len ? buf : "none";
}

uint16_t FaultMonitor::sourceCount(FaultSource s) const {
  uint16_t n = 0;
  for (uint8_t id = 1; id < FID_COUNT; id++) if (FAULT_TABLE[id].src == s) n += rec_[id].count;
  return n;
}

const TransitionRecord &FaultMonitor::logAt(uint8_t i) const {
  uint8_t start = (logN_ < LOG_RING_SIZE) ? 0 : logHead_;
  return log_[(start + i) % LOG_RING_SIZE];
}

void FaultMonitor::begin(uint32_t now) {
  state_ = SysState::NORMAL; stateSince_ = now; lastBeat_ = now;
  Serial.printf("SYSTEM_START t=%lu state=NORMAL (relay safe-start handled by protection layer)\n", (unsigned long)now);
}

void FaultMonitor::noteAdc(uint8_t flags, uint8_t ch) {
  if (flags & SENSOR_RANGE)  adcDetail_[0] = ch;
  if (flags & SENSOR_JUMP)   adcDetail_[1] = ch;
  if (flags & SENSOR_FROZEN) adcDetail_[2] = ch;
}

void FaultMonitor::collect(uint32_t now, const ProtectionRelay &p, const BmsSnapshot &s, bool cmd, bool fb) {
  uint32_t m = 0;
  auto set = [&](uint8_t id, uint8_t detail) { m |= (1UL << id); detailNow_[id] = detail; };

  for (uint8_t i = 0; i < NUM_CELLS; i++) noteAdc(p.cellChannel(i).flags(), i);
  noteAdc(p.loadChannel().flags(), DETAIL_LOAD);

  uint8_t pf = p.faults();
  if (pf & FAULT_OV)     set(FID_CELL_OVERVOLT, s.strongest_idx);
  if (pf & FAULT_UV)     set(FID_CELL_UNDERVOLT, s.weakest_idx);
  if (pf & FAULT_IMB)    set(FID_CELL_IMBALANCE_SEVERE, s.weakest_idx);
  if (pf & FAULT_OC)     set(FID_PACK_OVERCURRENT, DETAIL_PACK);
  if (pf & FAULT_RANGE)  set(FID_ADC_RANGE,  adcDetail_[0]);
  if (pf & FAULT_JUMP)   set(FID_ADC_JUMP,   adcDetail_[1]);
  if (pf & FAULT_FROZEN) set(FID_ADC_FROZEN, adcDetail_[2]);

  if (dbImbWarn_.update(s.state == BmsState::WARNING, now, IMB_WARN_ON_MS, IMB_WARN_OFF_MS))
    set(FID_CELL_IMBALANCE_WARN, s.weakest_idx);

  if (cmd != lastCmd_) { lastCmd_ = cmd; cmdChangedAt_ = now; }
  bool mism = (cmd != fb) && (now - cmdChangedAt_ >= RELAY_SETTLE_MS);
  if (dbStuckOpen_.update(mism && cmd, now, RELAY_MISMATCH_ON_MS, RELAY_MISMATCH_OFF_MS))   set(FID_RELAY_STUCK_OPEN, DETAIL_RELAY);
  if (dbStuckClosed_.update(mism && !cmd, now, RELAY_MISMATCH_ON_MS, RELAY_MISMATCH_OFF_MS)) set(FID_RELAY_STUCK_CLOSED, DETAIL_RELAY);

  if (now - lastBeat_ > COMM_TIMEOUT_MS) set(FID_COMM_TIMEOUT, DETAIL_LINK);

  uint32_t changed = m ^ active_;
  char dn[10];
  for (uint8_t id = 1; id <= FID_LAST_DETECTED; id++) {
    uint32_t bit = 1UL << id;
    FaultRecord &r = rec_[id];
    if (changed & bit) {
      if (m & bit) { r.active = true; if (++r.count == 1) r.firstMs = now; }
      else r.active = false;
      detailName(detailNow_[id], dn, sizeof(dn));
      Serial.printf("FAULT_EVENT t=%lu event=%s fault_id=%u fault=%s src=%s detail=%s\n", (unsigned long)now,
                    (m & bit) ? "SET" : "CLEAR", id, FAULT_TABLE[id].name, sourceName(FAULT_TABLE[id].src), dn);
    }
    if (m & bit) { r.lastMs = now; r.detail = detailNow_[id]; }
  }
  active_ = m;

  worst_ = Severity::NONE; worstId_ = FID_NONE;
  for (uint8_t id = 1; id <= FID_LAST_DETECTED; id++) {
    if ((m & (1UL << id)) && (uint8_t)FAULT_TABLE[id].sev > (uint8_t)worst_) { worst_ = FAULT_TABLE[id].sev; worstId_ = id; }
  }
}

bool FaultMonitor::fire(uint32_t now, SysEvent ev, uint8_t fid, uint8_t detail, const char *reason) {
  SysState next;
  if (!nextState(state_, ev, next)) return false;
  doTransition(now, next, fid, detail, reason);
  return true;
}

void FaultMonitor::doTransition(uint32_t now, SysState next, uint8_t fid, uint8_t detail, const char *reason) {
  SysState prev = state_;
  char dn[10]; detailName(detail, dn, sizeof(dn));
  seq_++;
  Serial.printf("TRANSITION seq=%u t=%lu prev=%s new=%s fault_id=%u fault=%s src=%s detail=%s reason=\"%s\"\n",
                seq_, (unsigned long)now, stateName(prev), stateName(next), fid, FAULT_TABLE[fid].name,
                sourceName(FAULT_TABLE[fid].src), dn, reason);

  TransitionRecord &r = log_[logHead_];
  r.t = now; r.seq = seq_; r.prev = prev; r.next = next; r.faultId = fid; r.detail = detail;
  logHead_ = (logHead_ + 1) % LOG_RING_SIZE;
  if (logN_ < LOG_RING_SIZE) logN_++;

  if (fid != FID_NONE) {
    snprintf(causeBuf_, sizeof(causeBuf_), "%s@%s", FAULT_TABLE[fid].name, dn);
    if (fid > FID_LAST_DETECTED) { rec_[fid].count++; rec_[fid].lastMs = now; rec_[fid].detail = detail; }
  }
  state_ = next; stateSince_ = now; transitions_++;

  switch (next) {
    case SysState::FAILSAFE: phase_ = VerifyPhase::WAIT_CLEAR; waitClean_ = false; attempts_ = 0; break;
    case SysState::DEGRADED: cleanRun_ = false; break;
    case SysState::NORMAL:   snprintf(causeBuf_, sizeof(causeBuf_), "none"); break;
    default: break;
  }
}

void FaultMonitor::enterFailsafe(uint32_t now, uint8_t cause, uint8_t detail) {
  if (entryN_ >= FAILSAFE_ENTRY_LIMIT && (now - entryT_[entryHead_]) < FAILSAFE_WINDOW_MS) {
    fire(now, SysEvent::CRITICAL_FAULT, FID_REPEATED_FAILSAFE, DETAIL_SYSTEM, "too many FAILSAFE entries in the window");
    return;
  }
  entryT_[entryHead_] = now;
  entryHead_ = (entryHead_ + 1) % FAILSAFE_ENTRY_LIMIT;
  if (entryN_ < FAILSAFE_ENTRY_LIMIT) entryN_++;
  fire(now, SysEvent::MAJOR_FAULT, cause, detail, "failsafe-level fault confirmed");
}

bool FaultMonitor::adcHealthy() const {
  for (uint8_t i = 0; i < NUM_CELLS; i++) {
    const SensorChannel &c = prot_->cellChannel(i);
    if (c.flags() || c.spread() == 0) return false;
  }
  const SensorChannel &l = prot_->loadChannel();
  return !(l.flags() || l.spread() == 0);
}

void FaultMonitor::verifyFail(uint32_t now, const char *reason) {
  attempts_++;
  Serial.printf("VERIFY_FAIL t=%lu attempt=%u/%u step=%s reason=\"%s\"\n", (unsigned long)now,
                attempts_, MAX_VERIFY_ATTEMPTS, phaseName(), reason);
  if (attempts_ >= MAX_VERIFY_ATTEMPTS) {
    fire(now, SysEvent::CRITICAL_FAULT, FID_VERIFY_FAILED, DETAIL_SYSTEM, "verification attempts exhausted");
    return;
  }
  phase_ = VerifyPhase::WAIT_CLEAR; waitClean_ = false;
}

void FaultMonitor::runVerification(uint32_t now, bool sevOk, const BmsSnapshot &s) {
  switch (phase_) {
    case VerifyPhase::WAIT_CLEAR:
      if (!sevOk) { waitClean_ = false; break; }
      if (!waitClean_) { waitClean_ = true; waitSince_ = now; break; }
      if (now - waitSince_ >= VER_CLEAR_MS) {
        phase_ = VerifyPhase::SENSORS; phaseSince_ = now;
        Serial.printf("VERIFY t=%lu step=SENSORS start\n", (unsigned long)now);
      }
      break;

    case VerifyPhase::SENSORS:
      if (!sevOk)         { verifyFail(now, "fault returned"); break; }
      if (!adcHealthy())  { verifyFail(now, "ADC channel not healthy"); break; }
      if (now - phaseSince_ >= VER_SENSOR_MS) {
        phase_ = VerifyPhase::RELAY; phaseSince_ = now;
        Serial.printf("VERIFY t=%lu step=RELAY start\n", (unsigned long)now);
      }
      break;

    case VerifyPhase::RELAY:
      if (!sevOk)         { verifyFail(now, "fault returned"); break; }
      if (cmd_ || fb_)    { verifyFail(now, "relay feedback does not match open command"); break; }
      if (now - phaseSince_ >= VER_RELAY_MS) {
        phase_ = VerifyPhase::BMS; phaseSince_ = now;
        Serial.printf("VERIFY t=%lu step=BMS start\n", (unsigned long)now);
      }
      break;

    case VerifyPhase::BMS:
      if (!sevOk)         { verifyFail(now, "fault returned"); break; }
      if (s.weakest_mV < UV_CLEAR_mV || s.strongest_mV > OV_CLEAR_mV || s.imbalance_mV > s.threshold_mV) {
        verifyFail(now, "cell data not within safe limits"); break;
      }
      if (now - phaseSince_ >= VER_BMS_MS) {
        Serial.printf("VERIFY t=%lu result=PASS\n", (unsigned long)now);
        fire(now, SysEvent::VERIFY_PASS, FID_NONE, DETAIL_NONE, "all verification steps passed, entering probation");
      }
      break;
  }
}

void FaultMonitor::update(uint32_t now, const ProtectionRelay &prot, const BmsSnapshot &snap,
                          bool cmdClosed, bool fbClosed) {
  prot_ = &prot; cmd_ = cmdClosed; fb_ = fbClosed;
  collect(now, prot, snap, cmdClosed, fbClosed);

  if (resetReq_) {
    resetReq_ = false;
    if (state_ == SysState::SHUTDOWN) {
      entryN_ = 0; entryHead_ = 0;
      fire(now, SysEvent::RESET, FID_NONE, DETAIL_NONE, "operator reset, restarting with verification");
      return;
    }
    Serial.printf("RESET_IGNORED t=%lu state=%s (reset only acts in SHUTDOWN)\n", (unsigned long)now, stateName(state_));
  }

  uint8_t detail = detailNow_[worstId_];
  switch (state_) {
    case SysState::NORMAL:
    case SysState::DEGRADED:
      if (worst_ == Severity::SHUTDOWN)      fire(now, SysEvent::CRITICAL_FAULT, worstId_, detail, "critical fault confirmed");
      else if (worst_ == Severity::FAILSAFE) enterFailsafe(now, worstId_, detail);
      else if (state_ == SysState::NORMAL) {
        if (worst_ == Severity::DEGRADED)    fire(now, SysEvent::MINOR_FAULT, worstId_, detail, "minor fault confirmed, derating");
      } else {
        if (worst_ == Severity::NONE) {
          if (!cleanRun_) { cleanRun_ = true; cleanSince_ = now; }
          else if (now - cleanSince_ >= DEGRADED_CLEAR_MS) fire(now, SysEvent::CLEARED, FID_NONE, DETAIL_NONE, "fault-free probation completed");
        } else cleanRun_ = false;
      }
      break;

    case SysState::FAILSAFE:
      if (worst_ == Severity::SHUTDOWN)                         fire(now, SysEvent::CRITICAL_FAULT, worstId_, detail, "critical fault confirmed");
      else if (now - stateSince_ >= FAILSAFE_MAX_MS)            fire(now, SysEvent::CRITICAL_FAULT, FID_FAILSAFE_TIMEOUT, DETAIL_SYSTEM, "FAILSAFE time limit exceeded");
      else runVerification(now, (uint8_t)worst_ < (uint8_t)Severity::FAILSAFE, snap);
      break;

    case SysState::SHUTDOWN:
      break;
  }
}

void FaultMonitor::dumpLog() const {
  char dn[10];
  Serial.printf("---- structured transition log (%u records) ----\n", logN_);
  for (uint8_t i = 0; i < logN_; i++) {
    const TransitionRecord &r = logAt(i);
    detailName(r.detail, dn, sizeof(dn));
    Serial.printf("LOG seq=%u t=%lu prev=%s new=%s fault_id=%u fault=%s detail=%s\n", r.seq, (unsigned long)r.t,
                  stateName(r.prev), stateName(r.next), r.faultId, FAULT_TABLE[r.faultId].name, dn);
  }
}

void FaultMonitor::printSummary() const {
  Serial.printf("Fault sources (count): BATTERY=%u ADC=%u RELAY=%u COMM=%u SYSTEM=%u | verify attempts: %u/%u\n",
                sourceCount(FaultSource::BATTERY), sourceCount(FaultSource::ADC), sourceCount(FaultSource::RELAY),
                sourceCount(FaultSource::COMM), sourceCount(FaultSource::SYSTEM), attempts_, MAX_VERIFY_ATTEMPTS);
}
