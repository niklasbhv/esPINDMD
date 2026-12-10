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

namespace storage::flash {

/**
 * Invoked around writes to the internal flash, which pause the PSRAM. Set
 * once on boot by components streaming from the PSRAM, e.g. the SM16380
 * matrix driver, before any other task runs.
 */
struct Hooks {
  void (*hold)() = nullptr;
  void (*release)() = nullptr;
};

inline Hooks hooks;

/**
 * Held while writing to the internal flash, e.g. NVS or an update. Keep it
 * short and don't draw to the matrix while holding it, drawing waits for
 * the release.
 */
class Guard {
 public:
  Guard() {
    if (hooks.hold) hooks.hold();
  }
  ~Guard() {
    if (hooks.release) hooks.release();
  }
  Guard(const Guard&) = delete;
  Guard& operator=(const Guard&) = delete;
};

}  // namespace storage::flash
