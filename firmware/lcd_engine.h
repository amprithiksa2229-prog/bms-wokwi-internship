#pragma once
#include <stdint.h>
#include "bms_engine.h"

// =====================  TUNABLE SETTINGS  =====================
constexpr uint8_t  LCD_COLS = 20, LCD_ROWS = 4;   // 20x4 character LCD
constexpr uint8_t  LCD_PAGES = 3;                 // battery / system / telemetry
constexpr uint32_t LCD_REFRESH_MS = 200;          // how often screen content is recomputed (5 Hz)
constexpr uint32_t LCD_FLUSH_MS   = 20;           // gap between small write slices
constexpr uint8_t  LCD_CHAR_BUDGET = 20;          // max changed characters sent per slice
constexpr uint32_t LCD_PAGE_MS    = 3000;         // time each page stays on screen
constexpr uint32_t ACK_DENIED_MS  = 2000;         // how long "ACK denied" message stays
// ==============================================================

// Thin hardware abstraction: the engine never touches the LCD library directly.
class LcdPort {
public:
  virtual void setCursor(uint8_t col, uint8_t row) = 0;
  virtual void writeChar(char c) = 0;
  virtual ~LcdPort() {}
};

// Everything the display needs, filled in by the main program each loop pass.
struct DisplayData {
  const BmsSnapshot *snap;
  const char *stateName;     // "NORMAL", "TRIPPED"...
  bool     relayClosed;
  uint16_t trips;
  uint32_t transitions, uptime_s, maxGapUs;
  bool     critical;         // true -> dedicated fault screen overrides everything
  const char *faultText;     // fault names shown on the fault screen
  const char *faultMsg;      // bottom line of the fault screen
};

// Fault stays on screen until the operator explicitly acknowledges AND the fault is gone.
class FaultLatch {
public:
  bool update(bool criticalNow) {            // returns true while fault screen must show
    live_ = criticalNow;
    if (criticalNow) latched_ = true;
    return latched_;
  }
  void ack(uint32_t now) {
    if (!latched_) return;
    if (live_) denyUntil_ = now + ACK_DENIED_MS;   // cannot clear a live fault
    else { latched_ = false; denyUntil_ = 0; }
  }
  bool active() const { return latched_; }
  bool live() const { return live_; }
  bool denied(uint32_t now) const { return denyUntil_ != 0 && (int32_t)(denyUntil_ - now) > 0; }
private:
  bool latched_ = false, live_ = false;
  uint32_t denyUntil_ = 0;
};

class LcdEngine {
public:
  explicit LcdEngine(LcdPort &port);
  void update(const DisplayData &d, uint32_t now);   // call every loop pass, never blocks long

  uint8_t  page() const { return page_; }
  uint32_t charsWritten() const { return written_; }
  uint32_t renders() const { return renders_; }
  uint8_t  savedPercent() const;      // vs. clearing and redrawing the whole screen each refresh

private:
  struct Held { int32_t v = 0; bool init = false; };
  static int32_t hold(Held &h, int32_t value, int32_t band);

  void track(const BmsSnapshot &s);
  void render(const DisplayData &d);
  void renderFault(const DisplayData &d);
  void putLine(uint8_t row, const char *fmt, ...);
  void flush(uint16_t budget);

  LcdPort &port_;
  char next_[LCD_ROWS][LCD_COLS];    // what the screen SHOULD show
  char shown_[LCD_ROWS][LCD_COLS];   // what the screen DOES show
  uint8_t  page_ = 0;
  uint32_t pageSince_ = 0, lastRender_ = 0, lastFlush_ = 0;
  bool forceRender_ = true, fullFlush_ = false, faultMode_ = false;
  uint32_t renders_ = 0, written_ = 0;

  Held hAvg_, hSoc_, hWV_, hSV_, hImb_, hThr_, hLoad_, hC_, hSaved_;
  uint8_t weakIdx_ = 0, strongIdx_ = 0;
  bool idxInit_ = false;
};
