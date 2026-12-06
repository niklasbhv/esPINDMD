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

#include "Wifi.hpp"

#include <esp_mac.h>
#include <esp_wifi.h>
#include <psa/crypto.h>

#include <algorithm>
#include <cstring>

#include "storage/Configuration.hpp"

namespace network::wifi {

namespace {

void wipe(std::string& text) {
  std::fill(text.begin(), text.end(), '\0');
  text.clear();
}

bool isPsk(const std::string& text) {
  return text.length() == PSK_LENGTH * 2 &&
         std::all_of(text.begin(), text.end(), [](char c) {
           return isxdigit(static_cast<unsigned char>(c));
         });
}

/**
 * Function used to derive the WPA2 pre-shared key, as specified by IEEE
 * 802.11i: PBKDF2-HMAC-SHA1(password, SSID, 4096 iterations, 32 bytes)
 */
bool derivePsk(const std::string& pass, const std::string& network,
               std::string& key) {
  if (psa_crypto_init() != PSA_SUCCESS) return false;
  uint8_t derived[PSK_LENGTH];
  psa_key_derivation_operation_t operation = PSA_KEY_DERIVATION_OPERATION_INIT;
  bool ok =
      psa_key_derivation_setup(
          &operation, PSA_ALG_PBKDF2_HMAC(PSA_ALG_SHA_1)) == PSA_SUCCESS &&
      psa_key_derivation_input_integer(&operation,
                                       PSA_KEY_DERIVATION_INPUT_COST,
                                       PSK_ITERATIONS) == PSA_SUCCESS &&
      psa_key_derivation_input_bytes(
          &operation, PSA_KEY_DERIVATION_INPUT_SALT,
          reinterpret_cast<const uint8_t*>(network.data()),
          network.length()) == PSA_SUCCESS &&
      psa_key_derivation_input_bytes(
          &operation, PSA_KEY_DERIVATION_INPUT_PASSWORD,
          reinterpret_cast<const uint8_t*>(pass.data()),
          pass.length()) == PSA_SUCCESS &&
      psa_key_derivation_output_bytes(&operation, derived, sizeof(derived)) ==
          PSA_SUCCESS;
  psa_key_derivation_abort(&operation);
  if (ok) {
    static const char digits[] = "0123456789abcdef";
    key.clear();
    for (uint8_t byte : derived) {
      key += digits[byte >> 4];
      key += digits[byte & 0x0f];
    }
  }
  memset(derived, 0, sizeof(derived));
  return ok;
}

}  // namespace

bool consumePassword() {
  if (password.empty()) {
    if (psk.empty()) return false;
    psk.clear();
    psk_ssid.clear();
    Serial.println(
        "Wi-Fi: Removed the password, connecting to an open network");
    return true;
  }
  if (ssid.empty()) {
    wipe(password);
    Serial.println(
        "Wi-Fi: Set network/wifi/ssid first, the password is derived using "
        "it");
    return false;
  }
  std::string key;
  bool ok = derivePsk(password, ssid, key);
  wipe(password);
  if (!ok) {
    Serial.println(
        "Wi-Fi: Failed to derive the key, the password is unchanged");
    return false;
  }
  bool changed = key != psk || psk_ssid != ssid;
  psk = key;
  psk_ssid = ssid;
  wipe(key);
  Serial.printf("Wi-Fi: Stored the key derived from the password for %s\r\n",
                ssid.c_str());
  return changed;
}

Wifi::Wifi(PortalCallbacks callbacks) : _callbacks(std::move(callbacks)) {}

/**
 * Function used to connect to the configured network, opens the setup
 * portal if that fails. Only blocks while trying to connect.
 */
void Wifi::begin() {
  Serial.println("Wi-Fi: Initializing the Wi-Fi component...");
  // The hostname contains the end of the MAC address to tell multiple
  // devices apart, it has to be set before the Wi-Fi is started. It is also
  // used as name of the access point of the setup portal.
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char hostname[20];
  snprintf(hostname, sizeof(hostname), "esPINDMD-%02x%02x%02x", mac[3], mac[4],
           mac[5]);
  _hostname = hostname;
  WiFi.setHostname(_hostname.c_str());
  _wm.setHostname(_hostname.c_str());
  // set the Wi-Fi mode
  WiFi.mode(WIFI_STA);
  Serial.printf("Wi-Fi: Hostname %s\r\n", _hostname.c_str());
  scrubDriverStorage();

  // Generated after starting the Wi-Fi, as the random number generator
  // only produces true random numbers while the radio is running
  _ap_password.clear();
  size_t characters = strlen(AP_PASSWORD_CHARACTERS);
  for (size_t i = 0; i < AP_PASSWORD_LENGTH; i++) {
    _ap_password += AP_PASSWORD_CHARACTERS[esp_random() % characters];
  }
  // set dark theme
  _wm.setClass("invert");
  // run the portal in the background, it is processed by loop()
  _wm.setConfigPortalBlocking(false);
  // auto close the setup portal after the timeout
  _wm.setConfigPortalTimeout(PORTAL_TIMEOUT_S);
  _wm.setAPCallback([this](WiFiManager*) {
    _portal_active = true;
    Serial.printf(
        "Wi-Fi: Opened the setup portal, connect to %s with "
        "password %s and open http://%s\r\n",
        _hostname.c_str(), _ap_password.c_str(),
        WiFi.softAPIP().toString().c_str());
    if (_callbacks.on_open) _callbacks.on_open();
  });
  // Keep the credentials entered in the portal in the configuration,
  // otherwise configured credentials would replace them on the next boot
  _wm.setSaveConfigCallback([this]() {
    ssid = _wm.getWiFiSSID().c_str();
    password = _wm.getWiFiPass().c_str();
    consumePassword();
    _credentials_saved = true;
  });

  // Configured credentials take precedence over the ones of the portal.
  // The derived key is used instead of the password, which the driver
  // accepts as 64 hex characters.
  if (!ssid.empty()) {
    std::string key = psk;
    if (!psk.empty() && psk_ssid != ssid) {
      Serial.printf(
          "Wi-Fi: The password was set for %s, set network/wifi/password "
          "again for %s\r\n",
          psk_ssid.c_str(), ssid.c_str());
      key.clear();
    }
    Serial.printf("Wi-Fi: Connecting to %s\r\n", ssid.c_str());
    _wm.preloadWiFi(ssid.c_str(), key.c_str());
  }
  if (_wm.autoConnect(_hostname.c_str(), _ap_password.c_str())) {
    Serial.printf("Wi-Fi: Connected to %s\r\n", WiFi.SSID().c_str());
  } else if (!_portal_active) {
    Serial.println("Wi-Fi: Failed to connect");
  }
  Serial.println("Wi-Fi: Initialized the Wi-Fi component!");
}

/**
 * Function used to process the setup portal while it is open
 */
void Wifi::loop() {
  if (!_portal_active) return;
  _wm.process();
  if (_wm.getConfigPortalActive()) return;

  // The portal closes after saving working credentials or the timeout
  _portal_active = false;
  bool connected = _credentials_saved && WiFi.status() == WL_CONNECTED;
  Serial.println(connected ? "Wi-Fi: Connected using the setup portal"
                           : "Wi-Fi: Setup portal timed out");
  if (_callbacks.on_close) _callbacks.on_close(connected);
}

/**
 * Function used to forget all credentials, the setup portal opens on the
 * next boot
 */
void Wifi::reset() {
  ssid.clear();
  wipe(password);
  psk.clear();
  psk_ssid.clear();
  _wm.resetSettings();
}

/**
 * Function used to remove a plain password from the storage of the Wi-Fi
 * driver, where the setup portal and older firmware leave it. It is
 * replaced by the derived key. Credentials only stored there are taken
 * over into the configuration first.
 */
void Wifi::scrubDriverStorage() {
  wifi_config_t config = {};
  if (esp_wifi_get_config(WIFI_IF_STA, &config) != ESP_OK) return;
  char* stored_password = reinterpret_cast<char*>(config.sta.password);
  std::string stored(stored_password,
                     strnlen(stored_password, sizeof(config.sta.password)));
  if (stored.empty() || isPsk(stored)) return;
  std::string stored_ssid(reinterpret_cast<char*>(config.sta.ssid),
                          strnlen(reinterpret_cast<char*>(config.sta.ssid),
                                  sizeof(config.sta.ssid)));

  if (ssid.empty() && !stored_ssid.empty()) {
    ssid = stored_ssid;
    password = stored;
    consumePassword();
    storage::configuration::Configuration::save();
    Serial.printf("Wi-Fi: Took over the credentials for %s\r\n", ssid.c_str());
  }
  std::fill(stored.begin(), stored.end(), '\0');

  memset(config.sta.password, 0, sizeof(config.sta.password));
  if (stored_ssid == psk_ssid && isPsk(psk)) {
    memcpy(config.sta.password, psk.data(), psk.length());
  }
  esp_wifi_set_storage(WIFI_STORAGE_FLASH);
  if (esp_wifi_set_config(WIFI_IF_STA, &config) == ESP_OK) {
    Serial.println("Wi-Fi: Removed the plain password from the driver");
  } else {
    Serial.println(
        "Wi-Fi: Failed to remove the plain password from the driver");
  }
}

bool Wifi::portalActive() const { return _portal_active; }

const std::string& Wifi::apSsid() const { return _hostname; }

const std::string& Wifi::apPassword() const { return _ap_password; }

const std::string& Wifi::hostname() const { return _hostname; }

}  // namespace network::wifi
