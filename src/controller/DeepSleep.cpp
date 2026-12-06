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

#include "DeepSleep.hpp"

#include <driver/gpio.h>
#include <esp_sleep.h>

namespace controller::deep_sleep {

namespace {

// Kept in the RTC memory, which keeps its content during deep sleep. Any
// other boot, e.g. after a power cycle, initializes it again.
RTC_DATA_ATTR time_t sleep_until = 0;
RTC_DATA_ATTR int8_t held_pin = -1;

[[noreturn]] void sleepFor(int64_t seconds) {
  // Wakes up early to compensate the drift of the internal oscillator
  uint64_t duration_us =
      static_cast<uint64_t>(seconds * (1.0f - DRIFT_MARGIN)) * 1000000ULL;
  if (held_pin >= 0) {
    gpio_hold_en(static_cast<gpio_num_t>(held_pin));
    gpio_deep_sleep_hold_en();
  }
  Serial.flush();
  esp_sleep_enable_timer_wakeup(duration_us);
  esp_deep_sleep_start();
}

void releaseHold() {
  if (held_pin >= 0) {
    gpio_hold_dis(static_cast<gpio_num_t>(held_pin));
    gpio_deep_sleep_hold_dis();
  }
  held_pin = -1;
  sleep_until = 0;
}

}  // namespace

void DeepSleep::enter(time_t until, time_t now, int8_t pin) {
  sleep_until = until;
  held_pin = pin;
  sleepFor(until - now);
}

void DeepSleep::resumeIfEarly(const std::function<bool(time_t&)>& read_time) {
  bool timer = esp_sleep_get_wakeup_causes() & BIT(ESP_SLEEP_WAKEUP_TIMER);
  if (!timer || sleep_until == 0) {
    releaseHold();
    return;
  }
  time_t now = 0;
  if (!read_time(now)) {
    // Better awake too early than asleep forever
    Serial.println("DeepSleep: Failed to read the RTC, waking up");
    releaseHold();
    return;
  }
  int64_t remaining = static_cast<int64_t>(sleep_until) - now;
  if (remaining > RESLEEP_THRESHOLD_S) {
    Serial.printf("DeepSleep: Woke up %lld s early, sleeping again\r\n",
                  static_cast<long long>(remaining));
    sleepFor(remaining);
  }
  Serial.println("DeepSleep: Woke up from the deep sleep");
  releaseHold();
}

}  // namespace controller::deep_sleep
