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

#include <cstddef>

namespace network::tls {

/**
 * Resources a TLS session needs: internal RAM for its buffers and slots of
 * the PSA key store for its keys. Running out of either makes new TLS
 * sessions fail with PSA_ERROR_INSUFFICIENT_MEMORY (-0x008D).
 */
struct Resources {
  size_t heap_free;     // free internal RAM
  size_t heap_largest;  // largest free block of it
  size_t heap_min;      // lowest free internal RAM since boot
  size_t slots_used;    // occupied PSA key slots
  size_t slots_free;    // empty PSA key slots
};

Resources read();

// Prints the resources on the serial console, prefixed with the component
void print(const char* component, const char* reason);

}  // namespace network::tls
