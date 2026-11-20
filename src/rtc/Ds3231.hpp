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
#include <sys/time.h>

namespace rtc {

// Use the real time clock if one is connected
inline bool enable = true;

constexpr uint8_t ADDRESS = 0x68;
// Registers, see the datasheet
constexpr uint8_t REG_SECONDS = 0x00;
constexpr uint8_t REG_CONTROL = 0x0E;
constexpr uint8_t REG_STATUS = 0x0F;
constexpr uint8_t REG_TEMPERATURE = 0x11;
// Oscillator stop flag, set if the time stopped, e.g. without a battery
constexpr uint8_t STATUS_OSF = 0x80;
// Disables the oscillator while running on the battery if set
constexpr uint8_t CONTROL_EOSC = 0x80;
constexpr uint8_t MONTH_CENTURY = 0x80;
constexpr uint8_t HOUR_12H = 0x40;
constexpr uint8_t HOUR_PM = 0x20;
// The temperature is converted every 64 seconds
constexpr uint32_t TEMPERATURE_INTERVAL_MS = 60000;
// Time between attempts to reach a RTC that stopped responding
constexpr uint32_t RETRY_INTERVAL_MS = 10000;
// Times before this one are treated as invalid, 2024-01-01 00:00:00 UTC
constexpr time_t MIN_VALID_TIME = 1704067200;

/**
 * Optional DS3231 real time clock, e.g. the Adafruit DS3231 Precision RTC
 * connected to the STEMMA QT port. Keeps the time while the device is
 * powered off, using its backup battery. The time is stored in UTC, so it
 * does not depend on the timezone.
 *
 * The I2C bus needs to be started beforehand.
 */
class Ds3231 {
 private:
  bool _responding = false;
  // Whether the RTC holds a valid time, false after it lost power
  bool _valid = false;
  // NAN until the first reading and while the RTC is not responding
  float _temperature = NAN;
  uint32_t _last_attempt = 0;

  bool configure();
  bool readTemperature(float& temperature);

 public:
  bool begin();
  bool loop();
  bool read(time_t& utc);
  bool readAligned(struct timeval& now);
  bool write(time_t utc);
  bool responding() const;
  bool valid() const;
  float temperature() const;
};

}  // namespace rtc
