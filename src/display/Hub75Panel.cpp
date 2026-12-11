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

#include "Hub75Panel.hpp"

namespace display::matrix {

bool Hub75Panel::begin(const PanelConfig& config) {
  // Only a single row of panels is supported
  HUB75_I2S_CFG mxconfig(config.res_x,                    // module width
                         config.res_y,                    // module height
                         config.count_x * config.count_y  // chain length
  );
  mxconfig.gpio.r1 = config.r1;
  mxconfig.gpio.g1 = config.g1;
  mxconfig.gpio.b1 = config.b1;
  mxconfig.gpio.r2 = config.r2;
  mxconfig.gpio.g2 = config.g2;
  mxconfig.gpio.b2 = config.b2;
  mxconfig.gpio.a = config.a;
  mxconfig.gpio.b = config.b;
  mxconfig.gpio.c = config.c;
  mxconfig.gpio.d = config.d;
  mxconfig.gpio.e = config.e;
  mxconfig.gpio.lat = config.lat;
  mxconfig.gpio.oe = config.oe;
  mxconfig.gpio.clk = config.clk;
  mxconfig.clkphase = false;
  _display = std::make_unique<MatrixPanel_I2S_DMA>(mxconfig);
  return _display->begin();
}

}  // namespace display::matrix
