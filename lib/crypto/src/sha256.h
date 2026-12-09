// SPDX-License-Identifier: GPL-3.0-or-later
// SHA-256 (FIPS 180-4), HMAC-SHA256 (RFC 2104) a HKDF-SHA256 (RFC 5869) pro odvození klíčů.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace sn {
namespace crypto {

constexpr size_t kHashLen = 32;

void sha256(const uint8_t* data, size_t len, uint8_t out[kHashLen]);
void hmac_sha256(const uint8_t* key, size_t key_len, const uint8_t* msg, size_t msg_len, uint8_t out[kHashLen]);
// HKDF: extract + expand do out_len bajtů (out_len <= 255 * 32).
void hkdf_sha256(const uint8_t* salt, size_t salt_len, const uint8_t* ikm, size_t ikm_len,
                 const uint8_t* info, size_t info_len, uint8_t* out, size_t out_len);

}  // namespace crypto
}  // namespace sn
