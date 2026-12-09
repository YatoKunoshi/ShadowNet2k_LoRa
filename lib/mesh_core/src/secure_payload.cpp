// SPDX-License-Identifier: GPL-3.0-or-later
#include "secure_payload.h"
#include <stdio.h>
#include <string.h>
#include "chacha20poly1305.h"
#include "sha256.h"

namespace sn {

void derive_session_key(const uint8_t shared[32], const uint8_t* salt, size_t salt_len,
                        const char* label, uint8_t key[32]) {
  char info[96];
  const int n = snprintf(info, sizeof info, "shadownet/payload/v1|%s", label);
  crypto::hkdf_sha256(salt, salt_len, shared, 32, (const uint8_t*)info, size_t(n), key, 32);
}

void make_nonce(uint32_t src_node, uint16_t msg_id, uint8_t nonce[12]) {
  for (int i = 0; i < 4; ++i) nonce[i] = uint8_t(src_node >> (8 * i));
  nonce[4] = uint8_t(msg_id); nonce[5] = uint8_t(msg_id >> 8);
  memset(nonce + 6, 0, 6);
}

// AAD = celá hlavička bez payload_len (type, flags, hop, src/dst, node, msg_id)
static size_t build_aad(const FrameHeader& h, uint8_t* aad) {
  aad[0] = h.type; aad[1] = uint8_t(h.flags | FF_ENCRYPTED); aad[2] = h.hop_limit;
  put_u32(aad + 3, h.src_addr); put_u32(aad + 7, h.dst_addr);
  put_u32(aad + 11, h.src_node); put_u32(aad + 15, h.dst_node); put_u32(aad + 19, h.via_node);
  put_u16(aad + 23, h.msg_id);
  return 25;
}
// hop_count se mění na každém skoku, proto není v AAD (přeposílání jej přepisuje).

bool seal_frame(const uint8_t key[32], Frame& f) {
  if (f.h.payload_len + kSecureTagLen > kMaxPayload) return false;
  uint8_t nonce[12], aad[32], tag[16];
  make_nonce(f.h.src_node, f.h.msg_id, nonce);
  const size_t al = build_aad(f.h, aad);
  uint8_t ct[kMaxPayload];
  crypto::aead_seal(key, nonce, aad, al, f.payload, f.h.payload_len, ct, tag);
  memcpy(f.payload, ct, f.h.payload_len);
  memcpy(f.payload + f.h.payload_len, tag, kSecureTagLen);
  f.h.payload_len = uint8_t(f.h.payload_len + kSecureTagLen);
  f.h.flags |= FF_ENCRYPTED;
  return true;
}

bool open_frame(const uint8_t key[32], Frame& f) {
  if (!(f.h.flags & FF_ENCRYPTED) || f.h.payload_len < kSecureTagLen) return false;
  const size_t cl = f.h.payload_len - kSecureTagLen;
  uint8_t nonce[12], aad[32], pt[kMaxPayload];
  make_nonce(f.h.src_node, f.h.msg_id, nonce);
  FrameHeader h = f.h;
  h.flags &= uint8_t(~FF_ENCRYPTED);          // AAD se počítá se stejným příznakem jako při seal
  const size_t al = build_aad(h, aad);
  if (!crypto::aead_open(key, nonce, aad, al, f.payload, cl, f.payload + cl, pt)) return false;
  memcpy(f.payload, pt, cl);
  f.h.payload_len = uint8_t(cl);
  f.h.flags &= uint8_t(~FF_ENCRYPTED);
  return true;
}

}  // namespace sn
