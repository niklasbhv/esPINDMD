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

#include <Arduino.h>

#include <ctime>
#include <functional>

namespace controller::deep_sleep {

// The timer of the deep sleep runs on an internal oscillator, which drifts
// by a few percent. The device wakes up this fraction of the remaining
// time early, checks the time using the RTC and sleeps again for the rest.
constexpr float DRIFT_MARGIN = 0.1f;
// Closer to the end, the device stays awake instead of sleeping again
constexpr int64_t RESLEEP_THRESHOLD_S = 120;

/**
 * Deep sleep of the whole device, during which it is unreachable. The end
 * of the sleep is kept in the RTC memory of the ESP32, which survives the
 * deep sleep but not a power cycle, so power cycling wakes the device up.
 */
class DeepSleep {
 public:
  // Puts the device into deep sleep until the given time, never returns.
  // The pin is held at its level while sleeping, e.g. to keep the matrix
  // dark, -1 for none.
  [[noreturn]] static void enter(time_t until, time_t now, int8_t held_pin);
  // Invoked early on boot. After waking up early from a deep sleep, the
  // device sleeps again for the rest, using read_time to get the accurate
  // time. Returns if the boot should continue.
  static void resumeIfEarly(const std::function<bool(time_t&)>& read_time);

  // Disallow creating an instance of this object
  DeepSleep() = delete;
};

}  // namespace controller::deep_sleep
