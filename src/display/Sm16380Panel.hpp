/**
 *  Copyright 2025 Niklas Meyer
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at
 *
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 */

#pragma once

#include <SM16380_DMA.h>

#include "display/Panel.hpp"

namespace display::matrix {

/**
 * Driver for panels with SM16380 S-PWM column drivers. The chips keep the
 * picture in their own memory, so drawing goes to a frame buffer in PSRAM
 * and show() uploads it.
 *
 * The chips are driven with 4 bits per colour. The brightness is applied
 * by scaling the colours on upload, as the brightness of the chips is part
 * of their configuration, which flashes the panel when rewritten.
 */
class Sm16380Panel : public Panel, public Adafruit_GFX {
 public:
  Sm16380Panel(int16_t width, int16_t height);
  ~Sm16380Panel() override;

  bool begin(const PanelConfig& config) override;
  const char* name() const override { return "SM16380"; }

  Adafruit_GFX& gfx() override { return *this; }
  void clear() override;
  void setBrightness(uint8_t brightness) override;
  void show() override;
  void stop() override;
  void flashHold() override { _panel.flashHold(); }
  void flashRelease() override { _panel.flashRelease(); }

  // Adafruit_GFX
  void drawPixel(int16_t x, int16_t y, uint16_t colour) override;
  void fillScreen(uint16_t colour) override;

 private:
  SM16380Panel _panel;
  // Unscaled picture in RGB565, so changing the brightness keeps it
  uint16_t* _frame = nullptr;
  uint8_t _brightness = 255;
  // Driver statistics already reported on the serial console
  SM16380Stats _reported = {};

  void reportStats();
  // RGB565 channel value to the scaled 4 bit level, per brightness
  uint8_t _levels5[32] = {};
  uint8_t _levels6[64] = {};

  void updateLevels();
};

}  // namespace display::matrix
