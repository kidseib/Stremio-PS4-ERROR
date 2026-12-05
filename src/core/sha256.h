// SHA-256, HMAC-SHA256 and PBKDF2-HMAC-SHA256, self-contained.
//
// Why here and not OpenSSL: Prism's PS4 build links only the system libraries
// (and libcurl), and the data folder's parent PIN record is the only thing that
// needs a hash. Pulling a crypto library in for one 32-byte digest would add a
// cross-build dependency for no gain. These are the standard FIPS 180-4 /
// RFC 2104 / RFC 8018 constructions, checked against their published test
// vectors in tests/test_sha256.cpp; nothing here is invented.
//
// Scope: a local household PIN, not a password database. PBKDF2 slows a guess
// down; it cannot make a four-digit PIN strong, and this header does not claim
// otherwise.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace sha256 {

// 32-byte digest of `data`.
void digest(const void *data, size_t size, uint8_t out[32]);
std::string digest_hex(const std::string &data);

void hmac(const void *key, size_t key_size, const void *data, size_t size, uint8_t out[32]);

// RFC 8018 PBKDF2 with HMAC-SHA256. `iterations` below 1 is treated as 1.
void pbkdf2(const std::string &password, const std::string &salt, int iterations, uint8_t out[32]);

std::string to_hex(const uint8_t *bytes, size_t size);

} // namespace sha256
