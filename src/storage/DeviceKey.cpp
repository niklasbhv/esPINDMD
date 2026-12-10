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

#include "DeviceKey.hpp"

#include <Preferences.h>
#include <esp_random.h>
#include <psa/crypto.h>

#include <algorithm>
#include <cstring>

#include "storage/FlashGuard.hpp"

namespace storage::device_key {

namespace {

constexpr psa_algorithm_t ALGORITHM = PSA_ALG_GCM;

/**
 * Function used to load the device key, generating it if requested
 *
 * @return false if there is no key or it could not be stored
 */
bool loadKey(uint8_t* key, bool create) {
  Preferences preferences;
  // Opening read only fails if nothing was stored yet
  if (preferences.begin(NVS_NAMESPACE, true)) {
    bool found = preferences.getBytes(NVS_KEY, key, KEY_LENGTH) == KEY_LENGTH;
    preferences.end();
    if (found) return true;
  }
  if (!create) return false;

  esp_fill_random(key, KEY_LENGTH);
  bool stored;
  {
    storage::flash::Guard flash_guard;
    stored = preferences.begin(NVS_NAMESPACE, false) &&
             preferences.putBytes(NVS_KEY, key, KEY_LENGTH) == KEY_LENGTH;
    preferences.end();
  }
  if (!stored) {
    Serial.println("DeviceKey: Failed to store the device key");
    memset(key, 0, KEY_LENGTH);
    return false;
  }
  Serial.println("DeviceKey: Generated the device key");
  return true;
}

/**
 * Function used to import the device key into PSA for a single operation
 */
bool importKey(const uint8_t* key, psa_key_id_t& key_id) {
  if (psa_crypto_init() != PSA_SUCCESS) return false;
  psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_type(&attributes, PSA_KEY_TYPE_AES);
  psa_set_key_bits(&attributes, KEY_LENGTH * 8);
  psa_set_key_usage_flags(&attributes,
                          PSA_KEY_USAGE_ENCRYPT | PSA_KEY_USAGE_DECRYPT);
  psa_set_key_algorithm(&attributes, ALGORITHM);
  return psa_import_key(&attributes, key, KEY_LENGTH, &key_id) == PSA_SUCCESS;
}

const uint8_t* magic() { return reinterpret_cast<const uint8_t*>(MAGIC); }

}  // namespace

bool DeviceKey::isSealed(const std::string& content) {
  return content.length() >= sizeof(MAGIC) + NONCE_LENGTH + TAG_LENGTH &&
         memcmp(content.data(), MAGIC, sizeof(MAGIC)) == 0;
}

bool DeviceKey::seal(const std::string& plaintext, std::string& sealed) {
  uint8_t key[KEY_LENGTH];
  psa_key_id_t key_id = 0;
  if (!loadKey(key, true)) return false;
  bool imported = importKey(key, key_id);
  memset(key, 0, sizeof(key));
  if (!imported) return false;

  // A random nonce, as a nonce must never repeat for the same key
  uint8_t nonce[NONCE_LENGTH];
  esp_fill_random(nonce, sizeof(nonce));
  sealed.assign(MAGIC, sizeof(MAGIC));
  sealed.append(reinterpret_cast<const char*>(nonce), sizeof(nonce));
  size_t header = sealed.length();
  sealed.resize(header + plaintext.length() + TAG_LENGTH);
  size_t length = 0;
  // The magic is authenticated as well, so the format can't be swapped
  bool ok = psa_aead_encrypt(
                key_id, ALGORITHM, nonce, sizeof(nonce), magic(), sizeof(MAGIC),
                reinterpret_cast<const uint8_t*>(plaintext.data()),
                plaintext.length(), reinterpret_cast<uint8_t*>(&sealed[header]),
                sealed.length() - header, &length) == PSA_SUCCESS &&
            length == plaintext.length() + TAG_LENGTH;
  psa_destroy_key(key_id);
  if (!ok) sealed.clear();
  return ok;
}

UnsealResult DeviceKey::unseal(const std::string& sealed,
                               std::string& plaintext) {
  plaintext.clear();
  if (!isSealed(sealed)) return UnsealResult::INVALID_FORMAT;
  uint8_t key[KEY_LENGTH];
  psa_key_id_t key_id = 0;
  if (!loadKey(key, false)) return UnsealResult::NO_KEY;
  bool imported = importKey(key, key_id);
  memset(key, 0, sizeof(key));
  if (!imported) return UnsealResult::NO_KEY;

  const uint8_t* nonce =
      reinterpret_cast<const uint8_t*>(sealed.data()) + sizeof(MAGIC);
  size_t header = sizeof(MAGIC) + NONCE_LENGTH;
  size_t ciphertext_length = sealed.length() - header;
  plaintext.resize(ciphertext_length - TAG_LENGTH);
  size_t length = 0;
  // Fails for files sealed by another device or changed afterwards
  bool ok = psa_aead_decrypt(
                key_id, ALGORITHM, nonce, NONCE_LENGTH, magic(), sizeof(MAGIC),
                reinterpret_cast<const uint8_t*>(sealed.data()) + header,
                ciphertext_length, reinterpret_cast<uint8_t*>(&plaintext[0]),
                plaintext.length(), &length) == PSA_SUCCESS &&
            length == plaintext.length();
  psa_destroy_key(key_id);
  if (!ok) {
    std::fill(plaintext.begin(), plaintext.end(), '\0');
    plaintext.clear();
    return UnsealResult::WRONG_KEY;
  }
  return UnsealResult::SUCCESS;
}

}  // namespace storage::device_key
