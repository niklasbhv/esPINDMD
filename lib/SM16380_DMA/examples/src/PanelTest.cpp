// PanelTest: test patterns and every layout option of the driver, changed
// with single keys over the serial console (e.g. minicom). Each change
// restarts the driver, which also rewrites the configuration of the chips.
// Press h for the keys.
#include <Arduino.h>
#include <SM16380_DMA.h>
#include <driver/gpio.h>
#include <soc/gpio_reg.h>
#include <soc/io_mux_reg.h>
#include <soc/gpio_periph.h>

#include "ExamplePins.h"

using namespace sm16380;

SM16380Panel panel;
SM16380Layout layout = exampleLayout();
bool seamless = true;
int busDivider = 16;
int pattern = 0;
int movingRow = 0;
uint32_t movedAt = 0;

static const char *PATTERNS[] = {"bands",      "white",  "red",   "green", "blue",
                                 "moving row", "chips",  "rows of 8 (one at a time)"};
static const int PATTERN_COUNT = sizeof(PATTERNS) / sizeof(PATTERNS[0]);
static const char *ROW_B[] = {"low", "pulse", "high", "short"};
static const char *LANES[] = {"split", "first", "second"};
static const char *REGISTERS[] = {"default", "hx6158", "hx6158h", "uniform"};

static uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return SM16380Panel::color(r, g, b); }

static const uint16_t BAND_COLOURS[] = {rgb(255, 0, 0),   rgb(0, 255, 0),   rgb(0, 0, 255),   rgb(255, 255, 0),
                                        rgb(0, 255, 255), rgb(255, 0, 255), rgb(255, 128, 0), rgb(255, 255, 255)};

void draw() {
  int w = panel.width(), h = panel.height();
  panel.clear();
  switch (pattern) {
    case 0:  // 8 rows per band, each in its own colour: band n = rows 8n..8n+7
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) panel.setPixel(x, y, BAND_COLOURS[(y / 8) % 8]);
      break;
    case 1:
      panel.fill(rgb(255, 255, 255));
      break;
    case 2:
      panel.fill(rgb(255, 0, 0));
      break;
    case 3:
      panel.fill(rgb(0, 255, 0));
      break;
    case 4:
      panel.fill(rgb(0, 0, 255));
      break;
    case 5:  // a single white row, moving down every half second
      for (int x = 0; x < w; x++) panel.setPixel(x, movingRow, rgb(255, 255, 255));
      break;
    case 6:  // 16 columns per chip, each chip in its own colour
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) panel.setPixel(x, y, BAND_COLOURS[(x / 16) % 8]);
      break;
    case 7:  // one band of 8 rows at a time, white, moving every half second
      for (int y = (movingRow / 8) * 8; y < (movingRow / 8) * 8 + 8 && y < h; y++)
        for (int x = 0; x < w; x++) panel.setPixel(x, y, rgb(255, 255, 255));
      break;
  }
}

void printState() {
  SM16380Stats stats = panel.stats();
  Serial.printf(
      "PanelTest: pattern %s | scan 1/%d, rows %s, lanes %s%s, row change %d, B %s, A %s, registers %s, %s, "
      "bus divider %d, chain %s | %u uploads, %u restarts, %u overflows\r\n",
      PATTERNS[pattern], layout.scan, layout.rowSelect == RowSelect::Binary ? "binary" : "shift register",
      LANES[(int)layout.lanes], layout.swapHalves ? " (halves swapped)" : "", layout.advanceAt,
      ROW_B[(int)layout.rowB], layout.invertA ? "inverted" : "normal", REGISTERS[(int)layout.registers],
      seamless ? "seamless" : "blanking", busDivider, layout.firstShiftIsFar ? "normal" : "reversed", (unsigned)stats.uploads,
      (unsigned)stats.restarts, (unsigned)stats.overflows);
}

void restart() {
  panel.end();
  panel.setSeamless(seamless);
  panel.setBusDivider(busDivider);
  if (!panel.begin(PINS, layout)) {
    Serial.print("PanelTest: begin() refused this layout, see the log level ERROR output\r\n");
    return;
  }
  draw();
  panel.show();
  printState();
}

// Samples the levels at the pads of every bus pin while the driver runs and
// uploads the picture again and again:
// how often each pin was high and how often it changed. A pin that never
// changes is stuck, e.g. not driven or shorted.
void probePins() {
  static const char *NAMES[] = {"R1", "G1", "B1", "R2", "G2", "B2", "A", "B", "C", "D", "E", "LAT", "OE", "CLK"};
  const int8_t pins[] = {PINS.r1, PINS.g1, PINS.b1, PINS.r2, PINS.g2, PINS.b2, PINS.a,
                         PINS.b,  PINS.c,  PINS.d,  PINS.e,  PINS.lat, PINS.oe, PINS.clk};
  const int n = sizeof(pins) / sizeof(pins[0]);
  Serial.print("PanelTest: checking the pin levels...\r\n");
  for (int i = 0; i < n; i++)
    if (pins[i] >= 0) PIN_INPUT_ENABLE(GPIO_PIN_MUX_REG[pins[i]]);
  uint32_t high[14] = {}, changes[14] = {};
  const uint32_t samples = 200000;
  uint64_t last = 0;
  for (uint32_t s = 0; s < samples; s++) {
    // A new upload every 20000 samples, so the data lines and LAT move too
    if (s % 20000 == 0) panel.show();
    uint64_t in = REG_READ(GPIO_IN_REG) | (uint64_t)REG_READ(GPIO_IN1_REG) << 32;
    for (int i = 0; i < n; i++) {
      if (pins[i] < 0) continue;
      bool v = (in >> pins[i]) & 1;
      high[i] += v;
      if (s && v != ((last >> pins[i]) & 1)) changes[i]++;
    }
    last = in;
  }
  Serial.printf("PanelTest: pin levels over %u samples (high %%, changes):\r\n", (unsigned)samples);
  for (int i = 0; i < n; i++) {
    if (pins[i] < 0) {
      Serial.printf("  %-3s  not connected\r\n", NAMES[i]);
      continue;
    }
    Serial.printf("  %-3s GPIO %2d  %5.1f %%  %8u changes%s\r\n", NAMES[i], pins[i], 100.0 * high[i] / samples,
                  (unsigned)changes[i], changes[i] ? "" : "  <- stuck");
  }
}

void help() {
  Serial.print(
      "PanelTest keys:\r\n"
      "  p  next pattern          s  scan 1/32 <-> 1/64      r  row driver binary <-> shift register\r\n"
      "  b  next B mode           a  invert A                 l  next lane layout\r\n"
      "  w  swap halves           g  next register set        + / -  row change clock +/- 4\r\n"
      "  m  seamless <-> blanking d  next bus divider          c  reverse chain order\r\n"
      "  x  rewrite the config    v  check the pin levels     h  this help    Enter  state\r\n");
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  help();
  restart();
  delay(3000);  // time for the serial console to connect
  printState();
  probePins();
}

void loop() {
  if ((pattern == 5 || pattern == 7) && millis() - movedAt >= 500) {
    movedAt = millis();
    movingRow = (movingRow + (pattern == 7 ? 8 : 1)) % panel.height();
    draw();
    panel.show();
    Serial.printf("PanelTest: %s %d\r\n", pattern == 7 ? "band" : "row", pattern == 7 ? movingRow / 8 : movingRow);
  }
  while (Serial.available()) {
    char key = Serial.read();
    bool again = true;
    switch (key) {
      case 'p':
        pattern = (pattern + 1) % PATTERN_COUNT;
        movingRow = 0;
        draw();
        panel.show();
        printState();
        again = false;
        break;
      case 's':
        layout.scan = layout.scan == 64 ? 32 : 64;
        if (layout.scan == 64) layout.rowSelect = RowSelect::ShiftRegister;
        break;
      case 'r':
        layout.rowSelect = layout.rowSelect == RowSelect::Binary ? RowSelect::ShiftRegister : RowSelect::Binary;
        if (layout.rowSelect == RowSelect::Binary) layout.scan = 32;
        break;
      case 'b':
        layout.rowB = (RowB)(((int)layout.rowB + 1) % 4);
        break;
      case 'a':
        layout.invertA = !layout.invertA;
        break;
      case 'l':
        layout.lanes = (Lanes)(((int)layout.lanes + 1) % 3);
        break;
      case 'w':
        layout.swapHalves = !layout.swapHalves;
        break;
      case 'g':
        layout.registers = (Registers)(((int)layout.registers + 1) % 4);
        break;
      case '+':
        layout.advanceAt = min(layout.advanceAt + 4, MAX_ADVANCE_AT);
        break;
      case '-':
        layout.advanceAt = max(layout.advanceAt - 4, MIN_ADVANCE_AT);
        break;
      case 'm':
        seamless = !seamless;
        break;
      case 'd':
        busDivider = busDivider == 16 ? 24 : busDivider == 24 ? 32 : 16;
        break;
      case 'c':
        layout.firstShiftIsFar = !layout.firstShiftIsFar;
        break;
      case 'x':
        break;
      case 'v':
        probePins();
        again = false;
        break;
      case 'h':
      case '?':
        help();
        again = false;
        break;
      case '\r':
      case '\n':
        printState();
        again = false;
        break;
      default:
        again = false;
        break;
    }
    if (again) restart();
  }
}
