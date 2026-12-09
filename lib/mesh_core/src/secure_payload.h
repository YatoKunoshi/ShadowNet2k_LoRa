// SPDX-License-Identifier: GPL-3.0-or-later
// Šifrování POUZE payloadu rámce (#8). Hlavička zůstává čitelná pro směrování a je
// vázaná jako AAD: změna libovolného pole hlavičky způsobí odmítnutí rámce.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "proto_codec.h"

namespace sn {

constexpr uint8_t FF_ENCRYPTED = 0x10;   // příznak: payload je AEAD (ciphertext || tag16)
constexpr size_t  kSecureTagLen = 16;

// Odvození klíče relace: HKDF-SHA256(salt = nonce_a || nonce_b, ikm = X25519 sdílené tajemství,
// info = "shadownet/payload/v1" || label). Label odlišuje směry (PtP, klient↔služba).
void derive_session_key(const uint8_t shared[32], const uint8_t* salt, size_t salt_len,
                        const char* label, uint8_t key[32]);

// Nonce 12 B = src_node (4) || msg_id (2) || 0 (6). Unikátní, pokud se (src_node, msg_id) nepoužije dvakrát pod stejným klíčem.
void make_nonce(uint32_t src_node, uint16_t msg_id, uint8_t nonce[12]);

// Zašifruje f.payload in-place a nastaví FF_ENCRYPTED; payload_len += 16.
// Vrací false, pokud by se rámec nevešel do kMaxPayload.
bool seal_frame(const uint8_t key[32], Frame& f);
// Ověří a dešifruje; při chybě vrací false a payload nechá nedotčený.
bool open_frame(const uint8_t key[32], Frame& f);

}  // namespace sn
