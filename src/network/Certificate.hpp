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
#include <mbedtls/md.h>
#include <psa/crypto.h>

#include <functional>
#include <string>

namespace network::certificate {

// The key and the certificate are kept in the internal flash only, apart
// from the configuration, so the private key never ends up on the SD card
constexpr const char* NVS_NAMESPACE = "espindmd-tls";
constexpr const char* NVS_KEY_KEY = "key";
constexpr const char* NVS_KEY_CERTIFICATE = "crt";
constexpr const char* NVS_KEY_HOSTNAME = "host";
constexpr const char* NVS_KEY_ALGORITHM = "alg";

/**
 * Key algorithm of the certificate. The ESP32 has no ECC accelerator, so a
 * larger curve slows down the generation as well as every new connection,
 * as the server signs each TLS handshake with the key.
 */
struct KeyAlgorithm {
  // Stored with the certificate, a different one generates a new one
  const char* name;
  size_t bits;
  psa_algorithm_t hash;
  mbedtls_md_type_t md;
};

constexpr KeyAlgorithm ECDSA_P256 = {"ECDSA P-256", 256, PSA_ALG_SHA_256,
                                     MBEDTLS_MD_SHA256};
constexpr KeyAlgorithm ECDSA_P384 = {"ECDSA P-384", 384, PSA_ALG_SHA_384,
                                     MBEDTLS_MD_SHA384};
// Curves of the key, the options of the setting
constexpr const char* CURVE_P256 = "P-256";
constexpr const char* CURVE_P384 = "P-384";
// Curve of the key. Changing it replaces the certificate on the next boot,
// the browser then asks to trust the new one.
inline std::string curve = CURVE_P256;

// Key algorithm selected by the configuration
inline const KeyAlgorithm& keyAlgorithm() {
  return curve == CURVE_P384 ? ECDSA_P384 : ECDSA_P256;
}
// The clock is usually not set when the certificate is generated, so the
// validity does not depend on it. Browsers ask to trust self-signed
// certificates regardless of their validity.
constexpr const char* VALID_FROM = "20250101000000";
constexpr const char* VALID_UNTIL = "20491231235959";
constexpr size_t PEM_BUFFER_SIZE = 2048;

/**
 * Self-signed certificate of the web interface, using an ECDSA key
 * generated on the device. It is created on the first boot and kept across
 * reboots and updates, so the browser only asks to trust it once. Its
 * SHA-256 fingerprint allows checking that the browser shows the
 * certificate of this device.
 */
class Certificate {
 private:
  std::string _key_pem;
  std::string _certificate_pem;
  std::string _fingerprint;
  const char* _algorithm = "";

  bool load(const std::string& hostname);
  bool generate(const std::string& hostname);
  bool computeFingerprint();

 public:
  // Loads the certificate, generating a new one if none matches the
  // hostname and the key algorithm. on_generate is invoked before
  // generating, which takes a moment.
  bool begin(const std::string& hostname,
             const std::function<void()>& on_generate = nullptr);
  bool ready() const;
  // Deletes the stored certificate, a new one is generated on the next boot
  static bool remove();

  // PEM including the terminating null byte, as expected by the server
  const std::string& keyPem() const;
  const std::string& certificatePem() const;
  // SHA-256 of the certificate, e.g. "AB:CD:..."
  const std::string& fingerprint() const;
  // Key algorithm of the loaded certificate, e.g. "ECDSA P-256"
  const char* algorithm() const;
};

}  // namespace network::certificate
