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

#include <string>

namespace application::sleep {

// Turn the matrix off between start and end, local time as "HH:MM". The
// time frame may span midnight, e.g. from 22:00 to 07:00.
inline bool enable = false;
inline std::string start = "22:00";
inline std::string end = "07:00";

// Length of "HH:MM"
constexpr size_t TIME_LENGTH = 5;
constexpr uint16_t MINUTES_PER_DAY = 24 * 60;
// Pattern of a valid time, as used by Home Assistant to validate input
constexpr const char* TIME_PATTERN = "^([01][0-9]|2[0-3]):[0-5][0-9]$";

// Parses a time like "17:00" into the minutes since midnight
bool parseTime(const std::string& text, uint16_t& minutes);
// Validator of the start and end settings
bool validTime(const std::string& text, std::string& error);

/**
 * Sleep schedule of the matrix. It only acts when the time frame starts or
 * ends, so the matrix can still be turned on manually while sleeping, e.g.
 * using Home Assistant, and stays on until the next time frame starts.
 * Waking up only turns the matrix on again if the schedule turned it off.
 */
class Schedule {
 public:
  enum class Action { NONE, SLEEP, WAKE };

 private:
  bool _in_time_frame = false;
  // The schedule turned the matrix off and turns it on again
  bool _put_to_sleep = false;

 public:
  // Evaluates the schedule, minutes_of_day is negative while the time is
  // unknown. The caller turns the matrix off for SLEEP and on for WAKE.
  Action update(int16_t minutes_of_day, bool matrix_on);
  // Invoked when the matrix was turned on or off manually, which takes
  // precedence until the time frame starts or ends the next time
  void manualPowerChange();
  // Whether the current time is within the time frame of an enabled
  // schedule
  bool inTimeFrame() const;
};

}  // namespace application::sleep
