#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include "lcd_engine.h"

LcdEngine::LcdEngine(LcdPort &port) : port_(port) {
  memset(next_, ' ', sizeof(next_));
  memset(shown_, 0, sizeof(shown_));   // differs from next_ -> first flush paints everything
}

// A shown number only changes when the real value moves by at least 'band'.
// This stops ADC jitter from rewriting digits (a major source of visible flicker).
int32_t LcdEngine::hold(Held &h, int32_t value, int32_t band) {
  if (!h.init || abs(value - h.v) >= band) { h.v = value; h.init = true; }
  return h.v;
}

uint8_t LcdEngine::savedPercent() const {
  uint32_t eq = renders_ * LCD_COLS * LCD_ROWS;   // chars a clear-and-redraw design would send
  if (eq == 0 || written_ >= eq) return 0;
  return (uint8_t)(100 - (100ULL * written_) / eq);
}

void LcdEngine::putLine(uint8_t row, const char *fmt, ...) {
  char tmp[64];
  va_list ap; va_start(ap, fmt); vsnprintf(tmp, sizeof(tmp), fmt, ap); va_end(ap);
  uint8_t i = 0;
  for (; i < LCD_COLS && tmp[i]; i++) next_[row][i] = tmp[i];
  for (; i < LCD_COLS; i++) next_[row][i] = ' ';      // padding overwrites old text, no clear()
}

// Keep the displayed weakest/strongest cell steady while cells are nearly equal.
void LcdEngine::track(const BmsSnapshot &s) {
  if (!idxInit_) { weakIdx_ = s.weakest_idx; strongIdx_ = s.strongest_idx; idxInit_ = true; return; }
  if (s.weakest_idx != weakIdx_ && s.cell_mV[weakIdx_] > s.weakest_mV + 5) weakIdx_ = s.weakest_idx;
  if (s.strongest_idx != strongIdx_ && s.strongest_mV > s.cell_mV[strongIdx_] + 5) strongIdx_ = s.strongest_idx;
}

void LcdEngine::render(const DisplayData &d) {
  renders_++;
  if (d.critical) { renderFault(d); return; }
  const BmsSnapshot &s = *d.snap;
  track(s);

  switch (page_) {
    case 0: {   // ---- BATTERY STATUS ----
      static const char *const trendTxt[] = {"STBL", "RISE", "FALL"};
      putLine(0, "BATTERY STATUS   %u/%u", page_ + 1, LCD_PAGES);
      putLine(1, "Avg %4umV SoC %3u%%", (unsigned)hold(hAvg_, s.avg_mV, 5), (unsigned)hold(hSoc_, s.soc_pct, 1));
      putLine(2, "W:C%-2u%4u S:C%-2u%4u", weakIdx_ + 1, (unsigned)hold(hWV_, s.cell_mV[weakIdx_], 5),
              strongIdx_ + 1, (unsigned)hold(hSV_, s.cell_mV[strongIdx_], 5));
      putLine(3, "Imb%3umV/%3u %s", (unsigned)hold(hImb_, s.imbalance_mV, 6),
              (unsigned)hold(hThr_, s.threshold_mV, 2), trendTxt[(uint8_t)s.trend]);
      break;
    }
    case 1:     // ---- SYSTEM STATE ----
      putLine(0, "SYSTEM STATE     %u/%u", page_ + 1, LCD_PAGES);
      putLine(1, "State: %s", d.stateName);
      putLine(2, "Rly:%-6s Trips:%u", d.relayClosed ? "CLOSED" : "OPEN", (unsigned)d.trips);
      putLine(3, "Flt:%s", d.faultText);
      break;
    default: {  // ---- TELEMETRY ----
      unsigned c = (unsigned)hold(hC_, s.c_rate_x100, 3);
      putLine(0, "TELEMETRY        %u/%u", page_ + 1, LCD_PAGES);
      putLine(1, "Load%5umA %u.%02uC", (unsigned)hold(hLoad_, s.discharge_mA, 20), c / 100, c % 100);
      putLine(2, "Up%5lus Gap%5luus", (unsigned long)d.uptime_s, (unsigned long)d.maxGapUs);
      putLine(3, "Trans:%lu Saved:%u%%", (unsigned long)d.transitions, (unsigned)hold(hSaved_, savedPercent(), 1));
      break;
    }
  }
}

void LcdEngine::renderFault(const DisplayData &d) {
  size_t n = strlen(d.faultText);
  putLine(0, "** CRITICAL FAULT **");
  putLine(1, "%.20s", d.faultText);
  putLine(2, "%.20s", n > LCD_COLS ? d.faultText + LCD_COLS : "");
  putLine(3, "%.20s", d.faultMsg);
}

// Send only characters that differ from what is already on the screen.
void LcdEngine::flush(uint16_t budget) {
  for (uint8_t r = 0; r < LCD_ROWS; r++) {
    uint8_t c = 0;
    while (c < LCD_COLS) {
      if (next_[r][c] == shown_[r][c]) { c++; continue; }
      if (budget == 0) return;                         // resume on the next slice
      port_.setCursor(c, r);
      while (c < LCD_COLS && next_[r][c] != shown_[r][c] && budget > 0) {
        port_.writeChar(next_[r][c]);
        shown_[r][c] = next_[r][c];
        c++; budget--; written_++;
      }
    }
  }
}

void LcdEngine::update(const DisplayData &d, uint32_t now) {
  bool enteredOrLeftFault = (d.critical != faultMode_);
  if (enteredOrLeftFault) {                 // fault override: draw at once, no waiting
    faultMode_ = d.critical;
    forceRender_ = true; fullFlush_ = true; pageSince_ = now;
  }
  if (!faultMode_ && now - pageSince_ >= LCD_PAGE_MS) {   // non-blocking page rotation
    page_ = (page_ + 1) % LCD_PAGES;
    pageSince_ = now; forceRender_ = true;
  }
  if (forceRender_ || now - lastRender_ >= LCD_REFRESH_MS) {
    render(d);
    lastRender_ = now; forceRender_ = false;
  }
  if (fullFlush_) {
    flush(LCD_ROWS * LCD_COLS); fullFlush_ = false; lastFlush_ = now;
  } else if (now - lastFlush_ >= LCD_FLUSH_MS) {
    flush(LCD_CHAR_BUDGET); lastFlush_ = now;
  }
}
