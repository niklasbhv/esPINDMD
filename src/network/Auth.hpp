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

namespace network::auth {

// Default credentials, the password has to be changed on the first login.
// They are documented, so a session logged in with them can only change
// the password.
constexpr const char* DEFAULT_USERNAME = "admin";
constexpr const char* DEFAULT_PASSWORD = "esPINDMD";

// User of the web interface
inline std::string username = DEFAULT_USERNAME;
// Password as entered in the configuration file, the menu or the web
// interface. It is replaced by its hash right away and never stored, an
// empty password restores the default password.
inline std::string password = "";
// Salted PBKDF2 hash of the password, the default password is used while
// empty: "pbkdf2-sha256$<iterations>$<salt as hex>$<hash as hex>"
inline std::string password_hash = "";

constexpr size_t USERNAME_MAX_LENGTH = 32;
constexpr size_t PASSWORD_MIN_LENGTH = 8;
constexpr size_t PASSWORD_MAX_LENGTH = 63;
// Slows down guessing the password from a stolen hash, while keeping the
// login responsive on the ESP32. Stored with the hash, so changing it
// keeps existing hashes valid.
constexpr uint32_t PBKDF2_ITERATIONS = 10000;
constexpr size_t SALT_LENGTH = 16;
constexpr size_t HASH_LENGTH = 32;

// Sessions are kept in memory, a reboot logs out everyone
constexpr size_t MAX_SESSIONS = 4;
constexpr size_t TOKEN_LENGTH = 32;
constexpr uint32_t SESSION_IDLE_TIMEOUT_MS = 30 * 60 * 1000;
constexpr uint32_t SESSION_MAX_AGE_MS = 24 * 60 * 60 * 1000;
// Failed logins beyond the free ones lock the login with a doubling delay
constexpr uint8_t FREE_LOGIN_ATTEMPTS = 3;
constexpr uint32_t MAX_LOCKOUT_MS = 5 * 60 * 1000;

enum class LoginResult { SUCCESS, WRONG_CREDENTIALS, LOCKED_OUT };
enum class SessionState { INVALID, VALID, PASSWORD_CHANGE_REQUIRED };

/**
 * Credentials and sessions of the web interface.
 *
 * The settings above belong to the main loop, while logins are checked by
 * the task of the web server. The main loop hands the credentials over
 * using sync(), all other functions are thread safe.
 */
class Auth {
 public:
  // Replaces the assigned password with its hash, an empty one restores the
  // default password. The default password itself is rejected, it would
  // skip changing it. Returns true if the stored hash changed.
  static bool applyPassword();
  // Hands the credentials over to the web server, ends all sessions if
  // they changed
  static void sync();
  // Restores the default credentials, e.g. after forgetting the password
  static void resetLogin();
  // True until the default password was changed
  static bool defaultPassword();

  // Checks the credentials, creates a session on success. Sessions of the
  // default password can only change the password.
  static LoginResult login(const std::string& user, const std::string& pass,
                           std::string& token, uint32_t& retry_after_s,
                           bool& password_change_required);
  static SessionState session(const std::string& token);
  static void logout(const std::string& token);

  // Disallow creating an instance of this object
  Auth() = delete;
};

}  // namespace network::auth
