// SPDX-License-Identifier: GPL-3.0-or-later
// X25519 (RFC 7748) pro výměnu klíčů v handshaku klient ↔ služba.
#pragma once
#include <stdint.h>

namespace sn {
namespace crypto {

// out = scalar · point (Montgomery u-souřadnice, little-endian 32 B). Vždy 32 B výstup.
void x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]);
// Veřejný klíč ze soukromého (basepoint 9).
void x25519_public(uint8_t pub[32], const uint8_t priv[32]);
// Vrací false, pokud je výsledek nulový (malé podgrupy) – handshake se musí odmítnout.
bool x25519_shared(uint8_t shared[32], const uint8_t priv[32], const uint8_t peer_pub[32]);

}  // namespace crypto
}  // namespace sn
