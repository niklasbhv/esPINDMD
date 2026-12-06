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

#include "Sleep.hpp"

namespace application::sleep {

bool parseTime(const std::string& text, uint16_t& minutes) {
  if (text.length() != TIME_LENGTH || text[2] != ':' || !isdigit(text[0]) ||
      !isdigit(text[1]) || !isdigit(text[3]) || !isdigit(text[4])) {
    return false;
  }
  uint16_t hours = (text[0] - '0') * 10 + (text[1] - '0');
  uint16_t mins = (text[3] - '0') * 10 + (text[4] - '0');
  if (hours > 23 || mins > 59) return false;
  minutes = hours * 60 + mins;
  return true;
}

bool validTime(const std::string& text, std::string& error) {
  uint16_t minutes;
  if (parseTime(text, minutes)) return true;
  error = "Expected a time like 17:00";
  return false;
}

/**
 * Function used to check if the time is within the time frame, which
 * includes the start and excludes the end
 */
static bool within(uint16_t now, uint16_t from, uint16_t to) {
  // An empty time frame never sleeps
  if (from == to) return false;
  if (from < to) return now >= from && now < to;
  // Spans midnight
  return now >= from || now < to;
}

Schedule::Action Schedule::update(int16_t minutes_of_day, bool matrix_on) {
  uint16_t from = 0;
  uint16_t to = 0;
  // Without the time or a valid time frame the schedule is inactive
  bool active = enable && minutes_of_day >= 0 && parseTime(start, from) &&
                parseTime(end, to);
  bool in_time_frame =
      active && within(static_cast<uint16_t>(minutes_of_day), from, to);
  // Only decided once the time is known
  if (_skip_current && minutes_of_day >= 0) {
    _skip_current = false;
    if (in_time_frame) {
      _in_time_frame = true;
      return Action::NONE;
    }
  }
  if (in_time_frame == _in_time_frame) return Action::NONE;
  _in_time_frame = in_time_frame;

  if (in_time_frame) {
    // Already off, e.g. turned off manually, so nothing to wake up later
    if (!matrix_on) return Action::NONE;
    _put_to_sleep = true;
    return Action::SLEEP;
  }
  // Also left when the schedule is disabled while sleeping
  if (!_put_to_sleep) return Action::NONE;
  _put_to_sleep = false;
  return matrix_on ? Action::NONE : Action::WAKE;
}

void Schedule::manualPowerChange() { _put_to_sleep = false; }

void Schedule::skipCurrentTimeFrame() { _skip_current = true; }

bool Schedule::inTimeFrame() const { return _in_time_frame; }

}  // namespace application::sleep
