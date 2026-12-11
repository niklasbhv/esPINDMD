// SPDX-License-Identifier: GPL-3.0-or-later
// Part of the esPINDMD copy of SM16380_DMA, under the same license; see LICENSE.
// Host checks of the 1/64 scan with a shift-register row driver (esPINDMD,
// not part of upstream SM16380_DMA).
#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <vector>

#include "../src/sm16380_encoder.h"

using namespace sm16380;

static int failures = 0;
#define CHECK(c, ...)                \
  do {                               \
    if (!(c)) {                      \
      printf("FAIL: " __VA_ARGS__);  \
      printf("\n");                  \
      failures++;                    \
    }                                \
  } while (0)

struct Setup {
  Encoder e;
  std::vector<uint16_t> fb, buf;
  Stream s;
  Setup(int px, bool swap, Lanes lanes = Lanes::Split) {
    e.rows = 64;
    e.rowSelect = RowSelect::ShiftRegister;
    e.laneLayout = lanes;
    e.swapHalves = swap;
    e.setLayout(px, 1, Corner::TopLeft, false);
    fb.resize(e.width * e.height);
    for (size_t i = 0; i < fb.size(); i++) fb[i] = (uint16_t)((rand() & 0xfff));
    e.fb = fb.data();
    buf.resize(8u << 20);
    s = {buf.data(), buf.size(), 0};
    e.out = &s;
    e.reset();
  }
};

// The line state on each rising clock edge (k = 2: low word, high word)
static std::vector<uint16_t> edges(const Stream &s, size_t from, size_t to) {
  std::vector<uint16_t> r;
  for (size_t i = from + 1; i < to; i++)
    if ((s.buf[i] & BUS_CLK) && !(s.buf[i - 1] & BUS_CLK)) r.push_back(s.buf[i]);
  return r;
}

static void checkLayout(int px, bool swap, Lanes lanes = Lanes::Split) {
  Setup t(px, swap, lanes);
  const int chips = lanes == Lanes::Split ? 4 : 8;
  CHECK(t.e.laneChips == chips, "lane chips %d", t.e.laneChips);
  t.e.upload(false);
  CHECK(!t.e.overflow, "overflow");
  std::vector<uint16_t> ed = edges(t.s, 0, t.s.n);
  size_t need = (size_t)64 * 16 * t.e.chainChips * 16;
  CHECK(ed.size() >= need, "upload has %zu clocks, needs %zu", ed.size(), need);
  // Every chip's pixel words: the chain is shifted out first chip first, the
  // first one ends up farthest away
  int bad = 0;
  size_t clk = 0;
  for (int y = 0; y < 64; y++)
    for (int slot = 0; slot < 16; slot++)
      for (int c = 0; c < t.e.chainChips; c++) {
        uint16_t lane[6] = {};
        for (int bit = 15; bit >= 0; bit--, clk++) {
          uint16_t w = ed[clk];
          for (int l = 0; l < 6; l++)
            if (w & (1 << l)) lane[l] |= 1 << bit;
          bool latch = (w & BUS_LAT) != 0;
          if (latch != (c == t.e.chainChips - 1 && bit == 0)) bad++;
        }
        // Where this chip sits: panel, then the chip within its half (or
        // within the whole width with a single lane)
        int panel = px - 1 - c / chips;
        int x = panel * PANEL_W + (c % chips) * 16 + slot;
        int left = x, right = x + PANEL_W / 2;
        if (swap) std::swap(left, right);
        uint16_t p1 = t.fb[y * t.e.width + left], p2 = t.fb[y * t.e.width + right];
        if (lanes == Lanes::First) p1 = t.fb[y * t.e.width + x], p2 = 0;
        if (lanes == Lanes::Second) p1 = 0, p2 = t.fb[y * t.e.width + x];
        uint16_t want[6] = {(uint16_t)(((p1 >> 8) & 15) << 9), (uint16_t)(((p1 >> 4) & 15) << 9),
                            (uint16_t)((p1 & 15) << 9),        (uint16_t)(((p2 >> 8) & 15) << 9),
                            (uint16_t)(((p2 >> 4) & 15) << 9), (uint16_t)((p2 & 15) << 9)};
        for (int l = 0; l < 6; l++)
          if (lane[l] != want[l]) bad++;
      }
  const char *name = lanes == Lanes::First    ? " first lane"
                     : lanes == Lanes::Second ? " second lane"
                     : swap                   ? " swapped"
                                              : "";
  CHECK(bad == 0, "%dx1%s: %d wrong pixel words or latches", px, name, bad);
  printf("%dx1%s, 1/64: every chip's pixels checked\n", px, name);
}

// The scan of whole passes: one OE pulse and one row select pulse per row,
// the data bit C only on the pulse that starts over at row 0
static void checkScan(int shiftAt = ROW_CLKS - LOOK_BEHIND, bool bHigh = false) {
  Setup t(1, false);
  t.e.shiftAt = shiftAt;
  t.e.shiftBHigh = bHigh;
  t.e.upload(false);
  size_t from = t.s.n;
  for (int pass = 0; pass < 3; pass++) t.e.scanPass();
  std::vector<uint16_t> ed = edges(t.s, from, t.s.n);
  CHECK(ed.size() == (size_t)3 * 64 * ROW_CLKS, "scan clocks %zu", ed.size());
  int oe = 0, a = 0, tokens = 0, binary = 0;
  std::vector<size_t> tokenAt;
  for (size_t i = 1; i < ed.size(); i++) {
    if ((ed[i] & BUS_OE) && !(ed[i - 1] & BUS_OE)) oe++;
    if ((ed[i] & BUS_A) && !(ed[i - 1] & BUS_A)) {
      a++;
      if (!(ed[i] & BUS_B)) binary++;  // the latch is up around the shift clock
      if (ed[i] & BUS_C) {
        tokens++;
        tokenAt.push_back(i);
      }
    }
    if (ed[i] & (BUS_ADDR & ~(BUS_A | BUS_B | BUS_C))) binary++;  // D and E stay low
  }
  CHECK(oe >= 3 * 64 - 1 && oe <= 3 * 64, "OE pulses %d", oe);
  CHECK(a >= 3 * 64 - 1 && a <= 3 * 64, "row shift clocks %d", a);
  CHECK(tokens == 3, "row 0 tokens %d", tokens);
  for (size_t i = 1; i < tokenAt.size(); i++)
    CHECK(tokenAt[i] - tokenAt[i - 1] == (size_t)64 * ROW_CLKS, "token period %zu", tokenAt[i] - tokenAt[i - 1]);
  int bLow = 0;
  for (uint16_t w : ed) bLow += !(w & BUS_B);
  CHECK(binary == 0, "%d clocks with stray address lines", binary);
  CHECK(!bHigh || bLow == 0, "B low on %d clocks, expected high all the time", bLow);
  // The shift happens at the configured clock of the row: OE pulses start
  // rows, so count the clocks from the last OE pulse to each A edge
  int wrongAt = 0;
  size_t lastOe = 0;
  for (size_t i = 1; i < ed.size(); i++) {
    if ((ed[i] & BUS_OE) && !(ed[i - 1] & BUS_OE)) lastOe = i;
    // A rises one clock after the pulse starts
    if ((ed[i] & BUS_A) && !(ed[i - 1] & BUS_A) && lastOe && (int)(i - lastOe) != shiftAt + 1) wrongAt++;
  }
  CHECK(wrongAt == 0, "%d row shifts not at clock %d of their row", wrongAt, shiftAt);
  printf("1/64 scan, shift at %d%s: %d OE pulses, %d row shifts, %d row 0 tokens in 3 passes\n", shiftAt,
         bHigh ? ", B high" : "", oe, a, tokens);
}

// A continuous upload is padded to whole passes, so the scan state repeats
static void checkContinuous() {
  Setup t(2, false);
  t.e.upload(false);
  t.e.scanPass();
  ScanState before = t.e.sc;
  uint32_t c0 = t.e.clocks;
  t.e.upload(true);
  CHECK((t.e.clocks - c0) % t.e.scanClks() == 0, "continuous upload not whole passes");
  CHECK(t.e.sc.row == before.row && t.e.sc.phase == before.phase && t.e.sc.shiftLeft == before.shiftLeft,
        "scan state drifted: row %d->%d phase %d->%d", before.row, t.e.sc.row, before.phase, t.e.sc.phase);
  printf("2x1, 1/64: continuous upload keeps the scan state\n");
}

// Distinct two-row blocks of the scan pass the driver builds next (buildScan()
// in SM16380_DMA.cpp shares identical ones, 4 buffers with a shift register)
static int distinctBlocks(Encoder &e) {
  const int blockWords = 2 * 2 * ROW_CLKS;
  std::vector<uint16_t> pass(2 * e.scanClks() + 64);
  Stream s = {pass.data(), pass.size(), 0}, *keep = e.out;
  e.out = &s;
  e.scanPass();
  e.out = keep;
  CHECK(s.n == (size_t)e.rows / 2 * blockWords, "scan pass of %zu words", s.n);
  std::vector<std::vector<uint16_t>> blocks;
  for (size_t at = 0; at + blockWords <= s.n; at += blockWords) {
    std::vector<uint16_t> b(pass.begin() + at, pass.begin() + at + blockWords);
    bool known = false;
    for (auto &k : blocks) known = known || k == b;
    if (!known) blocks.push_back(b);
  }
  return (int)blocks.size();
}

// The scan pass starts wherever the last program left the scan: after a held
// upload, after a config and after continuous uploads of different frames
static void checkScanBlocks() {
  Setup t(2, false);
  int most = 0;
  t.e.upload(false);
  most = std::max(most, distinctBlocks(t.e));
  for (int frame = 0; frame < 20; frame++) {
    for (auto &p : t.fb) p = (uint16_t)(rand() & 0xfff);
    if (frame == 10) t.e.config();
    t.e.upload(frame != 10);
    most = std::max(most, distinctBlocks(t.e));
  }
  CHECK(most <= 4, "shift register scan pass has %d distinct blocks, the driver keeps 4", most);
  printf("1/64 scan: at most %d distinct two-row blocks per pass (driver keeps 4)\n", most);
}

static void checkConfig() {
  Setup t(1, false);
  t.e.config();
  // Register 0 goes out first: its third word (after 00AA and 01AA) is the scan
  std::vector<uint16_t> ed = edges(t.s, 0, t.s.n);
  // VSYNC 1 + 3, 8, 14, 8, then words of chainChips * 16 clocks followed by 8
  size_t n = t.e.chainChips * 16, at = 1 + 3 + 8 + 14 + 8 + 2 * (n + 8);
  uint16_t r = 0;
  for (int i = 0; i < 16; i++) r = r << 1 | (ed[at + i] & 1);
  CHECK(r == 0x023f, "scan register 0x%04x", r);
  printf("1/64: scan register 0x%04x\n", r);
}

// The words of register i of a config, R G B as written to the first lanes
static void configWords(Registers registers, int i, uint16_t &r, uint16_t &g, uint16_t &b) {
  Setup t(1, false);
  t.e.registers = registers;
  t.e.config();
  std::vector<uint16_t> ed = edges(t.s, 0, t.s.n);
  size_t n = t.e.chainChips * 16, perReg = 1 + 3 + 8 + 14 + 8 + 6 * (n + 8);
  size_t at = i * perReg + 1 + 3 + 8 + 14 + 8 + 2 * (n + 8);
  r = g = b = 0;
  for (int k = 0; k < 16; k++) {
    r = r << 1 | (ed[at + k] & 1);
    g = g << 1 | ((ed[at + k] >> 1) & 1);
    b = b << 1 | ((ed[at + k] >> 2) & 1);
  }
}

// The register sets of 1/64 panels go out instead of the 1/32 defaults
static void checkRegisterSets() {
  uint16_t r, g, b;
  configWords(Registers::Default, 13, r, g, b);
  CHECK(r == 0x0f00 && g == 0x0f00 && b == 0x0f00, "default register 0x0f: %04x %04x %04x", r, g, b);
  configWords(Registers::Hx6158, 13, r, g, b);
  CHECK(r == 0x0f40 && g == 0x0f40 && b == 0x0f40, "HX6158 register 0x0f: %04x %04x %04x", r, g, b);
  configWords(Registers::Hx6158, 10, r, g, b);
  CHECK(r == 0x0c30 && g == 0x0c18 && b == 0x0c24, "HX6158 register 0x0c: %04x %04x %04x", r, g, b);
  configWords(Registers::Hx6158H, 5, r, g, b);
  CHECK(r == 0x0768 && g == 0x0769 && b == 0x076b, "HX6158H register 0x07: %04x %04x %04x", r, g, b);
  configWords(Registers::Hx6158H, 0, r, g, b);
  CHECK(r == 0x023f, "HX6158H scan register %04x", r);
  printf("1/64: register sets HX6158 and HX6158H checked\n");
}

int main() {
  srand(1);
  checkLayout(1, false);
  checkLayout(1, true);
  checkLayout(2, false);
  checkLayout(2, false, Lanes::First);
  checkLayout(2, false, Lanes::Second);
  checkScan();
  checkScan(10, false);
  checkScan(116, true);
  checkContinuous();
  checkScanBlocks();
  checkConfig();
  checkRegisterSets();
  printf(failures ? "%d failed\n" : "all passed\n", failures);
  return failures != 0;
}
