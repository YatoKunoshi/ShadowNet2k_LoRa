// SPDX-License-Identifier: GPL-3.0-or-later
// ChaCha20-Poly1305 AEAD (RFC 8439). Čistý C++, bez závislostí; na ESP32 lze nahradit mbedTLS
// za stejné API (testy vektorů zůstávají).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace sn {
namespace crypto {

constexpr size_t kKeyLen = 32;
constexpr size_t kNonceLen = 12;
constexpr size_t kTagLen = 16;

// Zašifruje pt (len) do ct (stejná délka) a vypočte tag. Vrací 0 při úspěchu.
void aead_seal(const uint8_t key[kKeyLen], const uint8_t nonce[kNonceLen],
               const uint8_t* aad, size_t aad_len,
               const uint8_t* pt, size_t len, uint8_t* ct, uint8_t tag[kTagLen]);
// Ověří tag a dešifruje. Vrací false a nevyplní výstup, pokud tag nesedí.
bool aead_open(const uint8_t key[kKeyLen], const uint8_t nonce[kNonceLen],
               const uint8_t* aad, size_t aad_len,
               const uint8_t* ct, size_t len, const uint8_t tag[kTagLen], uint8_t* pt);

}  // namespace crypto
}  // namespace sn
