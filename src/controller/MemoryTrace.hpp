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
#include <esp_heap_caps.h>

namespace controller::memory {

/**
 * Prints the free memory after a step of the boot, so the log shows which
 * component takes how much. The internal RAM is the scarce one: DMA (the
 * matrix, the AES accelerator used by TLS), task stacks and Wi-Fi need it.
 */
inline void trace(const char* stage) {
  constexpr uint32_t INTERNAL = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  constexpr uint32_t DMA = MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA;
  Serial.printf(
      "Memory: %s: internal %u free (largest %u), DMA %u free (largest %u), "
      "PSRAM %u free\r\n",
      stage, static_cast<unsigned>(heap_caps_get_free_size(INTERNAL)),
      static_cast<unsigned>(heap_caps_get_largest_free_block(INTERNAL)),
      static_cast<unsigned>(heap_caps_get_free_size(DMA)),
      static_cast<unsigned>(heap_caps_get_largest_free_block(DMA)),
      static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
}

}  // namespace controller::memory
