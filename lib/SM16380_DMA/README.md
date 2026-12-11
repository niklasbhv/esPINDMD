# SM16380_DMA (vendored)

DMA driver for HUB75 panels with SM16380 S-PWM column drivers on the ESP32-S3,
used by esPINDMD for the `sm16380` matrix driver.

- Upstream: https://github.com/StubbyDevs/sm16380-esp32s3-dma
- Version: 0.2.0, commit `4536dcb` (2026-10-18)
- License: GPL-3.0-or-later, see [LICENSE](LICENSE). Copyright (C) 2026 StubbyDevs.

This copy is modified, the modified files say so in their header. The changes,
made for esPINDMD in December 2026, are listed below and are licensed under the
GPL-3.0-or-later as well.

The upstream README, examples and demo media are left out. The protocol notes
are kept in [extras/PROTOCOL.md](extras/PROTOCOL.md). The host tests of the
encoder run with `./test/run.sh`.

## Changes

Changes to this copy, marked with `esPINDMD` in the code:

- Every file got the license header of upstream 0.2.0, the modified ones a
  notice of the modification.

- `SM16380_DMA.cpp`: allocates the GDMA channel with the ESP-IDF 6 signature of
  `gdma_new_ahb_channel`, the previous one is kept for ESP-IDF 5.
- `sm16380_encoder.h`, `SM16380_DMA.h`, `SM16380_DMA.cpp`: 1/64 scan and
  shift-register row drivers (SM5368, DP32020), set using `scan`, `rowSelect`
  and `swapHalves` of `SM16380Layout`. The geometry constants `ROWS`, `CHIPS`
  and `SCAN_CLKS` became the members `rows`, `laneChips` and `scanClks()`.
  - The scan register (register 0) is written as `0x0200 | (rows - 1)`.
  - A shift-register row driver gets a pulse per row where the binary address
    would change: B (latch) and C (data) for 3 clocks, A (shift clock) from
    the second. C is only set on the pulse moving on to row 0. The clock of
    the pulse within the row (`shiftAt`) and whether B stays high all the time
    (`shiftBHigh`) can be set.
  - At 1/64 scan each chip drives all 64 rows of 16 columns, so R1 G1 B1 drive
    the left half of a panel and R2 G2 B2 the right half (4 chips each).
  - The 1/32 stream with binary row select is unchanged, the upstream golden
    hashes still pass.
- `SM16380_DMA.h`, `SM16380_DMA.cpp`: a scan pass is encoded into PSRAM and
  cut into blocks of two rows, identical blocks share one buffer in internal
  RAM (`buildScan()`). With a shift-register row driver only the block selecting
  row 0 differs, so each scan chain needs 4 blocks (7.4 KB) instead of a whole
  pass (59 KB at 1/64). With binary row select every block differs and the
  memory use stays as before. The words sent are unchanged.
- `SM16380_DMA.h`, `SM16380_DMA.cpp`: `end()` and a destructor stop the LCD
  and the DMA, release the GDMA channel and free the buffers, so the driver
  can be replaced at runtime.
- `sm16380_encoder.h`, `SM16380_DMA.h`, `SM16380_DMA.cpp`: `lanes` of
  `SM16380Layout` for 1/64 panels where one colour lane (R1 G1 B1 or R2 G2 B2)
  drives the full width with 8 chips instead of each lane driving one half.
- `sm16380_encoder.h`, `SM16380_DMA.h`, `SM16380_DMA.cpp`: two more register
  sets for 1/64 panels, set using `registers` of `SM16380Layout`. Their
  values are the SM16380SH profiles regtype58 ("P2.5 - SM16380SH - HX6158 -
  1/64") and regtype64 ("P2.5 - SM16380SH - HX6158H - 1/64") of
  [kingdo9/rpi-rgb-led-matrix_pwm_experiment](https://github.com/kingdo9/rpi-rgb-led-matrix_pwm_experiment)
  (`lib/spwm/registertest/data/sm16380sh.profiles`), where the default set is
  regtype2.
- `test/encoder_test.cpp`: adapted to the changes above. `test/scan64_test.cpp`
  and the second test in `test/run.sh` are new.
