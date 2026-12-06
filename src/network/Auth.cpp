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

#include "Auth.hpp"

#include <esp_random.h>
#include <psa/crypto.h>

#include <algorithm>
#include <cstring>
#include <mutex>

namespace network::auth {

namespace {

constexpr const char* HASH_SCHEME = "pbkdf2-sha256";

struct Session {
  std::string token;
  uint32_t created = 0;
  uint32_t used = 0;
  // Logged in with the default password, may only change it
  bool restricted = false;
};

// Guards everything below, shared by the main loop and the web server task
std::mutex state_lock;
std::string active_username;
std::string active_hash;
Session sessions[MAX_SESSIONS];
uint8_t failed_logins = 0;
uint32_t locked_at = 0;
uint32_t locked_for_ms = 0;

/**
 * Function used to overwrite a string before clearing it, so the password
 * does not linger in the memory
 */
void wipe(std::string& text) {
  std::fill(text.begin(), text.end(), '\0');
  text.clear();
}

std::string toHex(const uint8_t* data, size_t length) {
  static const char digits[] = "0123456789abcdef";
  std::string hex;
  hex.reserve(length * 2);
  for (size_t i = 0; i < length; i++) {
    hex += digits[data[i] >> 4];
    hex += digits[data[i] & 0x0f];
  }
  return hex;
}

bool fromHex(const std::string& hex, uint8_t* data, size_t length) {
  if (hex.length() != length * 2) return false;
  for (size_t i = 0; i < length; i++) {
    uint8_t byte = 0;
    for (size_t j = 0; j < 2; j++) {
      char c = hex[i * 2 + j];
      byte <<= 4;
      if (c >= '0' && c <= '9') {
        byte |= c - '0';
      } else if (c >= 'a' && c <= 'f') {
        byte |= c - 'a' + 10;
      } else {
        return false;
      }
    }
    data[i] = byte;
  }
  return true;
}

/**
 * Function used to compare two buffers in constant time, so the time taken
 * does not reveal how many bytes matched
 */
bool equalConstantTime(const uint8_t* a, const uint8_t* b, size_t length) {
  uint8_t difference = 0;
  for (size_t i = 0; i < length; i++) difference |= a[i] ^ b[i];
  return difference == 0;
}

bool pbkdf2(const std::string& pass, const uint8_t* salt, uint32_t iterations,
            uint8_t* out) {
  if (psa_crypto_init() != PSA_SUCCESS) return false;
  psa_key_derivation_operation_t operation = PSA_KEY_DERIVATION_OPERATION_INIT;
  bool ok =
      psa_key_derivation_setup(
          &operation, PSA_ALG_PBKDF2_HMAC(PSA_ALG_SHA_256)) == PSA_SUCCESS &&
      psa_key_derivation_input_integer(&operation,
                                       PSA_KEY_DERIVATION_INPUT_COST,
                                       iterations) == PSA_SUCCESS &&
      psa_key_derivation_input_bytes(&operation, PSA_KEY_DERIVATION_INPUT_SALT,
                                     salt, SALT_LENGTH) == PSA_SUCCESS &&
      psa_key_derivation_input_bytes(
          &operation, PSA_KEY_DERIVATION_INPUT_PASSWORD,
          reinterpret_cast<const uint8_t*>(pass.data()),
          pass.length()) == PSA_SUCCESS &&
      psa_key_derivation_output_bytes(&operation, out, HASH_LENGTH) ==
          PSA_SUCCESS;
  psa_key_derivation_abort(&operation);
  return ok;
}

bool createHash(const std::string& pass, std::string& hash) {
  uint8_t salt[SALT_LENGTH];
  uint8_t derived[HASH_LENGTH];
  esp_fill_random(salt, sizeof(salt));
  if (!pbkdf2(pass, salt, PBKDF2_ITERATIONS, derived)) return false;
  hash = std::string(HASH_SCHEME) + "$" + std::to_string(PBKDF2_ITERATIONS) +
         "$" + toHex(salt, sizeof(salt)) + "$" +
         toHex(derived, sizeof(derived));
  return true;
}

/**
 * Function used to check a password against a stored hash
 *
 * @return false if the password does not match or the hash is malformed
 */
bool verifyHash(const std::string& pass, const std::string& hash) {
  // <scheme>$<iterations>$<salt>$<hash>
  size_t first = hash.find('$');
  size_t second = hash.find('$', first + 1);
  size_t third = hash.find('$', second + 1);
  if (first == std::string::npos || second == std::string::npos ||
      third == std::string::npos || hash.compare(0, first, HASH_SCHEME) != 0) {
    return false;
  }
  uint32_t iterations =
      strtoul(hash.substr(first + 1, second - first - 1).c_str(), nullptr, 10);
  uint8_t salt[SALT_LENGTH];
  uint8_t expected[HASH_LENGTH];
  uint8_t derived[HASH_LENGTH];
  if (iterations == 0 ||
      !fromHex(hash.substr(second + 1, third - second - 1), salt,
               sizeof(salt)) ||
      !fromHex(hash.substr(third + 1), expected, sizeof(expected)) ||
      !pbkdf2(pass, salt, iterations, derived)) {
    return false;
  }
  return equalConstantTime(derived, expected, HASH_LENGTH);
}

void endAllSessions() {
  for (Session& session : sessions) session = Session();
}

bool expired(const Session& session, uint32_t now) {
  return now - session.used >= SESSION_IDLE_TIMEOUT_MS ||
         now - session.created >= SESSION_MAX_AGE_MS;
}

std::string createSession(bool restricted) {
  uint8_t random[TOKEN_LENGTH];
  esp_fill_random(random, sizeof(random));
  uint32_t now = millis();
  // Replace an unused or expired slot, otherwise the least recently used
  Session* slot = &sessions[0];
  for (Session& session : sessions) {
    if (session.token.empty() || expired(session, now)) {
      slot = &session;
      break;
    }
    if (session.used < slot->used) slot = &session;
  }
  slot->token = toHex(random, sizeof(random));
  slot->created = now;
  slot->used = now;
  slot->restricted = restricted;
  return slot->token;
}

}  // namespace

bool Auth::applyPassword() {
  if (password.empty()) {
    if (password_hash.empty()) return false;
    password_hash.clear();
    Serial.println(
        "Auth: Removed the password, the default password has to be changed "
        "on the next login");
    return true;
  }
  if (password == DEFAULT_PASSWORD) {
    wipe(password);
    Serial.println(
        "Auth: The default password can't be set, keeping the current one");
    return false;
  }
  std::string hash;
  bool ok = createHash(password, hash);
  wipe(password);
  if (!ok) {
    Serial.println("Auth: Failed to hash the password, it was not changed");
    return false;
  }
  password_hash = hash;
  Serial.println("Auth: Stored the hash of the new password");
  return true;
}

void Auth::sync() {
  std::lock_guard<std::mutex> guard(state_lock);
  if (active_username == username && active_hash == password_hash) return;
  // Changed credentials end all sessions, including the one changing them
  endAllSessions();
  active_username = username;
  active_hash = password_hash;
}

void Auth::resetLogin() {
  username = DEFAULT_USERNAME;
  password_hash.clear();
  sync();
}

bool Auth::defaultPassword() {
  std::lock_guard<std::mutex> guard(state_lock);
  return active_hash.empty();
}

LoginResult Auth::login(const std::string& user, const std::string& pass,
                        std::string& token, uint32_t& retry_after_s,
                        bool& password_change_required) {
  std::string expected_user;
  std::string hash;
  {
    std::lock_guard<std::mutex> guard(state_lock);
    uint32_t elapsed = millis() - locked_at;
    if (elapsed < locked_for_ms) {
      retry_after_s = (locked_for_ms - elapsed + 999) / 1000;
      return LoginResult::LOCKED_OUT;
    }
    expected_user = active_username;
    hash = active_hash;
  }

  // The password is checked for unknown users as well, so the response
  // time does not reveal whether the user exists. The default password is
  // public, so it is not hashed.
  bool valid;
  if (hash.empty()) {
    valid =
        pass.length() == strlen(DEFAULT_PASSWORD) &&
        equalConstantTime(reinterpret_cast<const uint8_t*>(pass.data()),
                          reinterpret_cast<const uint8_t*>(DEFAULT_PASSWORD),
                          pass.length());
  } else {
    valid = verifyHash(pass, hash);
  }
  valid = user == expected_user && valid;

  std::lock_guard<std::mutex> guard(state_lock);
  // The credentials may have changed while checking the hash
  if (valid && hash == active_hash) {
    failed_logins = 0;
    locked_for_ms = 0;
    password_change_required = hash.empty();
    token = createSession(password_change_required);
    return LoginResult::SUCCESS;
  }
  if (failed_logins < UINT8_MAX) failed_logins++;
  if (failed_logins > FREE_LOGIN_ATTEMPTS) {
    uint8_t shift = std::min<uint8_t>(failed_logins - FREE_LOGIN_ATTEMPTS, 16);
    locked_for_ms = std::min<uint32_t>(1000UL << (shift - 1), MAX_LOCKOUT_MS);
    locked_at = millis();
    Serial.printf("Auth: %u failed logins, locked for %lus\r\n", failed_logins,
                  static_cast<unsigned long>(locked_for_ms / 1000));
  }
  return LoginResult::WRONG_CREDENTIALS;
}

SessionState Auth::session(const std::string& token) {
  if (token.length() != TOKEN_LENGTH * 2) return SessionState::INVALID;
  std::lock_guard<std::mutex> guard(state_lock);
  uint32_t now = millis();
  for (Session& session : sessions) {
    if (session.token.empty()) continue;
    if (expired(session, now)) {
      session = Session();
      continue;
    }
    if (equalConstantTime(
            reinterpret_cast<const uint8_t*>(session.token.data()),
            reinterpret_cast<const uint8_t*>(token.data()), token.length())) {
      session.used = now;
      return session.restricted ? SessionState::PASSWORD_CHANGE_REQUIRED
                                : SessionState::VALID;
    }
  }
  return SessionState::INVALID;
}

void Auth::logout(const std::string& token) {
  std::lock_guard<std::mutex> guard(state_lock);
  for (Session& session : sessions) {
    if (!session.token.empty() && session.token == token) session = Session();
  }
}

}  // namespace network::auth
