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

namespace storage::device_key {

// The key never leaves the internal flash, so files sealed with it can
// only be opened by this device
constexpr const char* NVS_NAMESPACE = "espindmd-key";
constexpr const char* NVS_KEY = "aes";
constexpr size_t KEY_LENGTH = 32;
constexpr size_t NONCE_LENGTH = 12;
constexpr size_t TAG_LENGTH = 16;
// Identifies sealed files and their format, authenticated with the content
constexpr char MAGIC[8] = {'E', 'S', 'P', 'S', 'E', 'A', 'L', '1'};

enum class UnsealResult { SUCCESS, INVALID_FORMAT, WRONG_KEY, NO_KEY };

/**
 * Encryption of secrets stored on the SD card, e.g. private keys, using
 * AES-256-GCM with a random key generated on the device and kept in its
 * internal flash. The card alone reveals nothing, and changes to a sealed
 * file are detected. As the internal flash is not encrypted, someone
 * reading it out together with the card can still open the files.
 *
 * Sealed format: MAGIC | nonce | ciphertext | tag
 */
class DeviceKey {
 public:
  // Encrypts the plaintext, generates the device key on first use. Needs
  // the Wi-Fi to be started, as random numbers are only truly random while
  // the radio is running.
  static bool seal(const std::string& plaintext, std::string& sealed);
  static UnsealResult unseal(const std::string& sealed, std::string& plaintext);
  static bool isSealed(const std::string& content);

  // Disallow creating an instance of this object
  DeviceKey() = delete;
};

}  // namespace storage::device_key
