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

#include <WiFiClientSecure.h>

#include <string>

namespace network::trust {

// Own CA of the device on the SD card, e.g. of a self-hosted update server
// or MQTT broker. It is trusted in addition to the public CAs.
constexpr const char* CERTIFICATE_DIRECTORY = "/certs";
constexpr const char* OWN_CA_PATH = "/certs/ca.crt";
constexpr const char* README_PATH = "/certs/README.txt";
constexpr size_t MAX_CA_FILE_SIZE = 16384;

enum class Source {
  // The root certificates built into the firmware
  PUBLIC,
  // An own CA, e.g. /certs/ca.crt
  OWN,
};

/**
 * Certificates used to verify servers. The TLS client verifies a server
 * using either the public CAs or an own CA, not both at once. Clients
 * trusting both try the public CAs first and the own CA if the server
 * certificate is not trusted by them.
 */
class TrustStore {
 public:
  // Reads the own CA from the SD card, invoked on boot
  static void begin();
  static bool hasOwnCa();
  // PEM of the own CA, the TLS client keeps a pointer to it
  static const std::string& ownCaPem();
  static bool validCertificate(const std::string& pem);
  // Configures the client to verify servers using the source, pem is the
  // own CA to use, by default the one of the device
  static void apply(WiFiClientSecure& client, Source source,
                    const std::string* pem = nullptr);
  // Whether the last connection failed as the server certificate is not
  // trusted, in which case another source may be tried
  static bool verificationFailed(WiFiClientSecure& client);
  static const char* name(Source source);

  // Disallow creating an instance of this object
  TrustStore() = delete;
};

}  // namespace network::trust
