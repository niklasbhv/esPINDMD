// Wiring of the examples: an Adafruit Metro ESP32-S3 connected to the HUB75
// input of the panel. Change these to match your board.
#pragma once

#include <SM16380_DMA.h>

//                                 R1 G1 B1 R2 G2 B2  A   B   C   D   E   LAT OE CLK
static const SM16380Pins PINS = {2, 3, 4, 5, 6, 7, 14, 15, 16, 17, 18, 10, 9, 8};

// The panel: a P2.5 128x64 64S panel with SM5368 shift-register row drivers,
// where R1 G1 B1 drive the full width
static SM16380Layout exampleLayout() {
  SM16380Layout layout;
  layout.scan = 64;
  layout.rowSelect = sm16380::RowSelect::ShiftRegister;
  layout.lanes = sm16380::Lanes::First;
  return layout;
}
