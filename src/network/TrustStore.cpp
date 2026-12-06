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

#include "TrustStore.hpp"

#include <mbedtls/x509.h>
#include <mbedtls/x509_crt.h>

#include "storage/Sd.hpp"

// Root certificate bundle shipped with the framework
extern const uint8_t x509_crt_bundle_start[] asm(
    "_binary_x509_crt_bundle_start");
extern const uint8_t x509_crt_bundle_end[] asm("_binary_x509_crt_bundle_end");

namespace network::trust {

namespace {

std::string own_ca_pem;

}  // namespace

void TrustStore::begin() {
  using storage::sd::Sd;
  if (!Sd::available() || !Sd::exists(OWN_CA_PATH)) return;
  std::string pem;
  if (!Sd::readFile(OWN_CA_PATH, pem, MAX_CA_FILE_SIZE) ||
      !validCertificate(pem)) {
    Serial.printf("TrustStore: Ignoring %s, it is no valid PEM certificate\r\n",
                  OWN_CA_PATH);
    return;
  }
  own_ca_pem = pem;
  Serial.printf("TrustStore: Trusting the own CA %s\r\n", OWN_CA_PATH);
}

bool TrustStore::hasOwnCa() { return !own_ca_pem.empty(); }

const std::string& TrustStore::ownCaPem() { return own_ca_pem; }

bool TrustStore::validCertificate(const std::string& pem) {
  mbedtls_x509_crt crt;
  mbedtls_x509_crt_init(&crt);
  bool ok = mbedtls_x509_crt_parse(
                &crt, reinterpret_cast<const unsigned char*>(pem.c_str()),
                pem.length() + 1) == 0;
  mbedtls_x509_crt_free(&crt);
  return ok;
}

void TrustStore::apply(WiFiClientSecure& client, Source source,
                       const std::string* pem) {
  if (source == Source::OWN) {
    // A CA certificate takes precedence over the bundle
    client.setCACert((pem ? *pem : own_ca_pem).c_str());
    return;
  }
  client.setCACert(nullptr);
  client.setCACertBundle(x509_crt_bundle_start,
                         x509_crt_bundle_end - x509_crt_bundle_start);
}

bool TrustStore::verificationFailed(WiFiClientSecure& client) {
  char message[64];
  return client.lastError(message, sizeof(message)) ==
         MBEDTLS_ERR_X509_CERT_VERIFY_FAILED;
}

const char* TrustStore::name(Source source) {
  return source == Source::OWN ? "own CA" : "public CAs";
}

}  // namespace network::trust
