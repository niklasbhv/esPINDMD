# SM16380_DMA for esPINDMD

DMA driver for HUB75 LED panels with SM16380 S-PWM column drivers on the
ESP32-S3, used by esPINDMD for the `sm16380` matrix driver.

## Origin

This library is based on [SM16380_DMA](https://github.com/StubbyDevs/sm16380-esp32s3-dma)
by StubbyDevs, version 0.1.0 (commit `c0527fb`, 2026-10-18). All credit for
the driver, the reverse engineered protocol and the hardware scan design goes
to the original author. The original README, the protocol notes, the examples
and the tests can be found in the upstream repository.

esPINDMD uses it as the base for its own driver and extends its feature set
to work with the panels and hardware of the device. This copy is maintained
as part of esPINDMD and is not synchronised with upstream, so changes made
here are not part of the original library and problems with this copy
should be reported to esPINDMD, not to the original author.

The original library builds on the work listed in its acknowledgements:
[kingdo9/rpi-rgb-led-matrix_pwm_experiment](https://github.com/kingdo9/rpi-rgb-led-matrix_pwm_experiment),
[FalconChristmas/fpp](https://github.com/FalconChristmas/fpp),
[board707/DMD_STM32](https://github.com/board707/DMD_STM32) and
[mrcodetastic/ESP32-HUB75-MatrixPanel-DMA](https://github.com/mrcodetastic/ESP32-HUB75-MatrixPanel-DMA).

## Changes

Changes compared to upstream 0.1.0:

- `src/SM16380_DMA.cpp`: ported to ESP-IDF 6, which allocates the TX and RX
  channel of a GDMA pair in one call of `gdma_new_ahb_channel`. ESP-IDF 5 is
  still supported.
- Only the source code is kept, the examples, tests, protocol notes and the
  Arduino IDE metadata (`library.properties`) are removed.

## License

MIT, see [LICENSE](LICENSE). Copyright (c) 2026 StubbyDevs. The changes made
for esPINDMD are licensed under the MIT license as well.
