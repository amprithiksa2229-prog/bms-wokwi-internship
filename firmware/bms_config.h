#pragma once
#include <stdint.h>

// ---- Single point of scalability: change this ONE constant (4..16) ----
constexpr uint8_t NUM_CELLS = 8;

// Battery parameters (Li-ion 1S cells, mV / mAh)
constexpr uint16_t CELL_CAPACITY_mAh = 2000;
constexpr uint16_t CELL_MIN_mV = 2800;   // hard under-voltage limit
constexpr uint16_t CELL_MAX_mV = 4300;   // hard over-voltage limit

// Trend detection
constexpr uint8_t  TREND_WINDOW   = 5;   // samples between trend decisions
constexpr int16_t  TREND_DEADBAND = 2;   // mV, ignore smaller changes
