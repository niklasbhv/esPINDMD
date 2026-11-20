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

#include "Ds3231.hpp"

#include <time.h>

#include <cmath>

#include "bus/I2c.hpp"

namespace rtc {

using bus::i2c::I2c;

// Number of registers from the seconds up to and including the status
constexpr size_t REGISTER_COUNT = REG_STATUS + 1;
// Maximum time to wait for the next second when reading aligned
constexpr uint32_t ALIGN_TIMEOUT_MS = 1100;

static uint8_t fromBcd(uint8_t value) {
  return (value >> 4) * 10 + (value & 0x0F);
}

static uint8_t toBcd(uint8_t value) {
  return ((value / 10) << 4) | (value % 10);
}

/**
 * Function used to convert a date to the days since 1970-01-01, as newlib
 * offers no timegm. See https://howardhinnant.github.io/date_algorithms.html
 */
static int64_t daysFromCivil(int32_t year, uint32_t month, uint32_t day) {
  year -= month <= 2;
  const int32_t era = (year >= 0 ? year : year - 399) / 400;
  const uint32_t yoe = static_cast<uint32_t>(year - era * 400);
  const uint32_t doy =
      (153 * (month > 2 ? month - 3 : month + 9) + 2) / 5 + day - 1;
  const uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(doe) -
         719468;
}

/**
 * Function used to decode the time registers into an UTC timestamp
 *
 * @return false if the registers do not contain a valid date
 */
static bool decode(const uint8_t* reg, time_t& utc) {
  struct tm time = {};
  time.tm_sec = fromBcd(reg[0] & 0x7F);
  time.tm_min = fromBcd(reg[1] & 0x7F);
  if (reg[2] & HOUR_12H) {
    // Only written in 24 hour mode, but other software might use 12 hours
    time.tm_hour = fromBcd(reg[2] & 0x1F) % 12 + ((reg[2] & HOUR_PM) ? 12 : 0);
  } else {
    time.tm_hour = fromBcd(reg[2] & 0x3F);
  }
  time.tm_mday = fromBcd(reg[4] & 0x3F);
  time.tm_mon = fromBcd(reg[5] & 0x1F) - 1;
  time.tm_year = 100 + fromBcd(reg[6]) + ((reg[5] & MONTH_CENTURY) ? 100 : 0);

  int64_t days =
      daysFromCivil(time.tm_year + 1900, time.tm_mon + 1, time.tm_mday);
  utc = static_cast<time_t>(days * 86400 + time.tm_hour * 3600 +
                            time.tm_min * 60 + time.tm_sec);
  // Converting back detects invalid dates, e.g. the 31st of February
  struct tm check;
  gmtime_r(&utc, &check);
  return check.tm_sec == time.tm_sec && check.tm_min == time.tm_min &&
         check.tm_hour == time.tm_hour && check.tm_mday == time.tm_mday &&
         check.tm_mon == time.tm_mon && check.tm_year == time.tm_year;
}

/**
 * Function used to search for the RTC on the I2C bus
 *
 * @return true if a RTC was found
 */
bool Ds3231::begin() {
  Serial.println("RTC: Initializing the real time clock component...");
  if (!configure()) {
    Serial.println("RTC: No real time clock found, continuing without it");
    return false;
  }
  Serial.printf("RTC: Found a DS3231 at 0x%02X\r\n", ADDRESS);
  if (!_valid) {
    Serial.println(
        "RTC: The RTC lost its time, check the battery. It is set on the "
        "next NTP sync or manually using the menu");
  }
  _last_attempt = millis();
  float temperature;
  if (readTemperature(temperature)) _temperature = temperature;
  return true;
}

/**
 * Function used to check the state of the RTC and to make sure its
 * oscillator keeps running on the battery
 */
bool Ds3231::configure() {
  uint8_t reg[2];
  _responding = I2c::readRegisters(ADDRESS, REG_CONTROL, reg, sizeof(reg));
  if (!_responding) return false;
  if (reg[0] & CONTROL_EOSC) {
    uint8_t control = reg[0] & ~CONTROL_EOSC;
    I2c::writeRegisters(ADDRESS, REG_CONTROL, &control, 1);
  }
  _valid = (reg[1] & STATUS_OSF) == 0;
  return true;
}

bool Ds3231::readTemperature(float& temperature) {
  uint8_t reg[2];
  if (!I2c::readRegisters(ADDRESS, REG_TEMPERATURE, reg, sizeof(reg))) {
    return false;
  }
  // Two's complement with a resolution of 0.25 °C
  temperature = static_cast<int8_t>(reg[0]) + (reg[1] >> 6) * 0.25f;
  return true;
}

/**
 * Function used to read the time
 *
 * @param utc Seconds since the epoch in UTC
 * @return false if the RTC is not responding or holds no valid time
 */
bool Ds3231::read(time_t& utc) {
  if (!_responding) return false;
  uint8_t reg[REGISTER_COUNT];
  if (!I2c::readRegisters(ADDRESS, REG_SECONDS, reg, sizeof(reg))) {
    Serial.println("RTC: The real time clock stopped responding");
    _responding = false;
    _temperature = NAN;
    return false;
  }
  _valid = (reg[REG_STATUS] & STATUS_OSF) == 0;
  if (!_valid) return false;
  if (!decode(reg, utc) || utc < MIN_VALID_TIME) {
    _valid = false;
    return false;
  }
  return true;
}

/**
 * Function used to read the time right after the seconds changed, as the
 * RTC only provides full seconds. Blocks for up to a second.
 *
 * @param now Time with an accuracy of a few milliseconds
 */
bool Ds3231::readAligned(struct timeval& now) {
  uint8_t start;
  if (!_responding ||
      !I2c::readRegisters(ADDRESS, REG_SECONDS, &start, sizeof(start))) {
    return false;
  }
  uint32_t begin = millis();
  uint8_t seconds = start;
  while (seconds == start && millis() - begin < ALIGN_TIMEOUT_MS) {
    delay(2);
    if (!I2c::readRegisters(ADDRESS, REG_SECONDS, &seconds, 1)) break;
  }
  time_t utc;
  if (!read(utc)) return false;
  now.tv_sec = utc;
  // Without a change the position within the second is unknown
  now.tv_usec = seconds != start ? 0 : 500000;
  return true;
}

/**
 * Function used to set the time, the internal countdown restarts with the
 * write, so it should happen right at the start of the given second
 *
 * @param utc Seconds since the epoch in UTC
 */
bool Ds3231::write(time_t utc) {
  if (!_responding) return false;
  struct tm time;
  gmtime_r(&utc, &time);
  int year = time.tm_year + 1900;
  if (year < 2000 || year > 2199) return false;
  uint8_t reg[] = {
      toBcd(time.tm_sec),
      toBcd(time.tm_min),
      // Always written in 24 hour mode
      toBcd(time.tm_hour),
      static_cast<uint8_t>(time.tm_wday + 1),
      toBcd(time.tm_mday),
      static_cast<uint8_t>(toBcd(time.tm_mon + 1) |
                           (year >= 2100 ? MONTH_CENTURY : 0)),
      toBcd(year % 100),
  };
  uint8_t status;
  bool ok = I2c::writeRegisters(ADDRESS, REG_SECONDS, reg, sizeof(reg)) &&
            I2c::readRegisters(ADDRESS, REG_STATUS, &status, 1);
  if (ok) {
    // Marks the time as valid again
    status &= ~STATUS_OSF;
    ok = I2c::writeRegisters(ADDRESS, REG_STATUS, &status, 1);
  }
  if (!ok) {
    Serial.println("RTC: Failed to set the time");
    return false;
  }
  _valid = true;
  return true;
}

/**
 * Function used to read the temperature periodically and to reconnect to
 * a RTC that stopped responding. Needs to be called frequently.
 *
 * @return true if the temperature changed or the RTC stopped responding
 */
bool Ds3231::loop() {
  uint32_t interval = _responding ? TEMPERATURE_INTERVAL_MS : RETRY_INTERVAL_MS;
  if (millis() - _last_attempt < interval) return false;
  _last_attempt = millis();

  if (!_responding) {
    if (!configure()) return false;
    Serial.println("RTC: The real time clock is responding again");
  }

  float temperature;
  if (!readTemperature(temperature)) {
    Serial.println("RTC: The real time clock stopped responding");
    _responding = false;
    _temperature = NAN;
    return true;
  }
  bool changed = temperature != _temperature;
  _temperature = temperature;
  return changed;
}

bool Ds3231::responding() const { return _responding; }

bool Ds3231::valid() const { return _responding && _valid; }

float Ds3231::temperature() const { return _temperature; }

}  // namespace rtc
