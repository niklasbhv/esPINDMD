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

#include "TlsResources.hpp"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <psa/crypto.h>

namespace network::tls {

namespace {

constexpr uint32_t INTERNAL = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;

}  // namespace

Resources read() {
  Resources resources = {};
  resources.heap_free = heap_caps_get_free_size(INTERNAL);
  resources.heap_largest = heap_caps_get_largest_free_block(INTERNAL);
  resources.heap_min = heap_caps_get_minimum_free_size(INTERNAL);
  if (psa_crypto_init() == PSA_SUCCESS) {
    mbedtls_psa_stats_t stats;
    mbedtls_psa_get_stats(&stats);
    resources.slots_used = stats.MBEDTLS_PRIVATE(volatile_slots) +
                           stats.MBEDTLS_PRIVATE(persistent_slots) +
                           stats.MBEDTLS_PRIVATE(external_slots) +
                           stats.MBEDTLS_PRIVATE(half_filled_slots) +
                           stats.MBEDTLS_PRIVATE(cache_slots);
    resources.slots_free = stats.MBEDTLS_PRIVATE(empty_slots);
  }
  return resources;
}

void print(const char* component, const char* reason) {
  Resources r = read();
  Serial.printf(
      "%s: %s, internal RAM %u bytes free (largest block %u, lowest %u), "
      "PSA key slots %u used, %u free\r\n",
      component, reason, static_cast<unsigned>(r.heap_free),
      static_cast<unsigned>(r.heap_largest), static_cast<unsigned>(r.heap_min),
      static_cast<unsigned>(r.slots_used),
      static_cast<unsigned>(r.slots_free));
}

}  // namespace network::tls
