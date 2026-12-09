// SPDX-License-Identifier: GPL-3.0-or-later
#include "chacha20poly1305.h"
#include <string.h>

namespace sn {
namespace crypto {
namespace {

inline uint32_t rotl(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }
inline uint32_t ld32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24); }
inline void st32(uint8_t* p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

#define QR(a, b, c, d)                       \
  a += b; d ^= a; d = rotl(d, 16);           \
  c += d; b ^= c; b = rotl(b, 12);           \
  a += b; d ^= a; d = rotl(d, 8);            \
  c += d; b ^= c; b = rotl(b, 7);

void chacha_block(const uint8_t key[32], uint32_t counter, const uint8_t nonce[12], uint8_t out[64]) {
  uint32_t s[16] = {0x61707865, 0x3320646e, 0x79622d32, 0x6b206574};
  for (int i = 0; i < 8; ++i) s[4 + i] = ld32(key + 4 * i);
  s[12] = counter;
  for (int i = 0; i < 3; ++i) s[13 + i] = ld32(nonce + 4 * i);
  uint32_t x[16];
  memcpy(x, s, sizeof x);
  for (int i = 0; i < 10; ++i) {
    QR(x[0], x[4], x[8], x[12]) QR(x[1], x[5], x[9], x[13])
    QR(x[2], x[6], x[10], x[14]) QR(x[3], x[7], x[11], x[15])
    QR(x[0], x[5], x[10], x[15]) QR(x[1], x[6], x[11], x[12])
    QR(x[2], x[7], x[8], x[13]) QR(x[3], x[4], x[9], x[14])
  }
  for (int i = 0; i < 16; ++i) st32(out + 4 * i, x[i] + s[i]);
}
#undef QR

void chacha20_xor(const uint8_t key[32], uint32_t counter, const uint8_t nonce[12],
                  const uint8_t* in, size_t len, uint8_t* out) {
  uint8_t ks[64];
  while (len) {
    chacha_block(key, counter++, nonce, ks);
    const size_t n = len < 64 ? len : 64;
    for (size_t i = 0; i < n; ++i) out[i] = in[i] ^ ks[i];
    in += n; out += n; len -= n;
  }
}

// Poly1305 (donna-style, 32-bit limby) – RFC 8439 §2.5
struct Poly1305 {
  uint32_t r[5], h[5], pad[4];
  size_t leftover = 0; uint8_t buffer[16];

  explicit Poly1305(const uint8_t key[32]) {
    r[0] = (ld32(key + 0)) & 0x3ffffff;
    r[1] = (ld32(key + 3) >> 2) & 0x3ffff03;
    r[2] = (ld32(key + 6) >> 4) & 0x3ffc0ff;
    r[3] = (ld32(key + 9) >> 6) & 0x3f03fff;
    r[4] = (ld32(key + 12) >> 8) & 0x00fffff;
    memset(h, 0, sizeof h);
    for (int i = 0; i < 4; ++i) pad[i] = ld32(key + 16 + 4 * i);
  }

  void blocks(const uint8_t* m, size_t bytes, uint32_t hibit) {
    const uint32_t r0 = r[0], r1 = r[1], r2 = r[2], r3 = r[3], r4 = r[4];
    const uint32_t s1 = r1 * 5, s2 = r2 * 5, s3 = r3 * 5, s4 = r4 * 5;
    uint32_t h0 = h[0], h1 = h[1], h2 = h[2], h3 = h[3], h4 = h[4];
    while (bytes >= 16) {
      h0 += ld32(m + 0) & 0x3ffffff;
      h1 += (ld32(m + 3) >> 2) & 0x3ffffff;
      h2 += (ld32(m + 6) >> 4) & 0x3ffffff;
      h3 += (ld32(m + 9) >> 6) & 0x3ffffff;
      h4 += (ld32(m + 12) >> 8) | hibit;
      uint64_t d0 = (uint64_t)h0 * r0 + (uint64_t)h1 * s4 + (uint64_t)h2 * s3 + (uint64_t)h3 * s2 + (uint64_t)h4 * s1;
      uint64_t d1 = (uint64_t)h0 * r1 + (uint64_t)h1 * r0 + (uint64_t)h2 * s4 + (uint64_t)h3 * s3 + (uint64_t)h4 * s2;
      uint64_t d2 = (uint64_t)h0 * r2 + (uint64_t)h1 * r1 + (uint64_t)h2 * r0 + (uint64_t)h3 * s4 + (uint64_t)h4 * s3;
      uint64_t d3 = (uint64_t)h0 * r3 + (uint64_t)h1 * r2 + (uint64_t)h2 * r1 + (uint64_t)h3 * r0 + (uint64_t)h4 * s4;
      uint64_t d4 = (uint64_t)h0 * r4 + (uint64_t)h1 * r3 + (uint64_t)h2 * r2 + (uint64_t)h3 * r1 + (uint64_t)h4 * r0;
      uint32_t c = (uint32_t)(d0 >> 26); h0 = (uint32_t)d0 & 0x3ffffff;
      d1 += c; c = (uint32_t)(d1 >> 26); h1 = (uint32_t)d1 & 0x3ffffff;
      d2 += c; c = (uint32_t)(d2 >> 26); h2 = (uint32_t)d2 & 0x3ffffff;
      d3 += c; c = (uint32_t)(d3 >> 26); h3 = (uint32_t)d3 & 0x3ffffff;
      d4 += c; c = (uint32_t)(d4 >> 26); h4 = (uint32_t)d4 & 0x3ffffff;
      h0 += c * 5; c = h0 >> 26; h0 &= 0x3ffffff; h1 += c;
      m += 16; bytes -= 16;
    }
    h[0] = h0; h[1] = h1; h[2] = h2; h[3] = h3; h[4] = h4;
  }

  void update(const uint8_t* m, size_t bytes) {
    if (leftover) {
      size_t want = 16 - leftover; if (want > bytes) want = bytes;
      memcpy(buffer + leftover, m, want);
      bytes -= want; m += want; leftover += want;
      if (leftover < 16) return;
      blocks(buffer, 16, 1u << 24); leftover = 0;
    }
    if (bytes >= 16) { size_t n = bytes & ~size_t(15); blocks(m, n, 1u << 24); m += n; bytes -= n; }
    if (bytes) { memcpy(buffer, m, bytes); leftover = bytes; }
  }

  void finish(uint8_t mac[16]) {
    if (leftover) {
      size_t i = leftover; buffer[i++] = 1;
      for (; i < 16; ++i) buffer[i] = 0;
      blocks(buffer, 16, 0);
    }
    uint32_t h0 = h[0], h1 = h[1], h2 = h[2], h3 = h[3], h4 = h[4], c;
    c = h1 >> 26; h1 &= 0x3ffffff; h2 += c;
    c = h2 >> 26; h2 &= 0x3ffffff; h3 += c;
    c = h3 >> 26; h3 &= 0x3ffffff; h4 += c;
    c = h4 >> 26; h4 &= 0x3ffffff; h0 += c * 5;
    c = h0 >> 26; h0 &= 0x3ffffff; h1 += c;
    uint32_t g0 = h0 + 5; c = g0 >> 26; g0 &= 0x3ffffff;
    uint32_t g1 = h1 + c; c = g1 >> 26; g1 &= 0x3ffffff;
    uint32_t g2 = h2 + c; c = g2 >> 26; g2 &= 0x3ffffff;
    uint32_t g3 = h3 + c; c = g3 >> 26; g3 &= 0x3ffffff;
    uint32_t g4 = h4 + c - (1u << 26);
    uint32_t mask = (g4 >> 31) - 1;   // 0xFFFFFFFF pokud h >= p
    g0 &= mask; g1 &= mask; g2 &= mask; g3 &= mask; g4 &= mask;
    mask = ~mask;
    h0 = (h0 & mask) | g0; h1 = (h1 & mask) | g1; h2 = (h2 & mask) | g2;
    h3 = (h3 & mask) | g3; h4 = (h4 & mask) | g4;
    h0 = (h0) | (h1 << 26);
    h1 = ((h1 >> 6)) | (h2 << 20);
    h2 = ((h2 >> 12)) | (h3 << 14);
    h3 = ((h3 >> 18)) | (h4 << 8);
    uint64_t f;
    f = (uint64_t)h0 + pad[0]; h0 = (uint32_t)f;
    f = (uint64_t)h1 + pad[1] + (f >> 32); h1 = (uint32_t)f;
    f = (uint64_t)h2 + pad[2] + (f >> 32); h2 = (uint32_t)f;
    f = (uint64_t)h3 + pad[3] + (f >> 32); h3 = (uint32_t)f;
    st32(mac + 0, h0); st32(mac + 4, h1); st32(mac + 8, h2); st32(mac + 12, h3);
  }
};

void poly_tag(const uint8_t otk[32], const uint8_t* aad, size_t aad_len,
              const uint8_t* ct, size_t ct_len, uint8_t tag[16]) {
  Poly1305 p(otk);
  static const uint8_t zeros[16] = {0};
  p.update(aad, aad_len);
  p.update(zeros, (16 - (aad_len & 15)) & 15);
  p.update(ct, ct_len);
  p.update(zeros, (16 - (ct_len & 15)) & 15);
  uint8_t lens[16];
  for (int i = 0; i < 8; ++i) { lens[i] = uint8_t(uint64_t(aad_len) >> (8 * i)); lens[8 + i] = uint8_t(uint64_t(ct_len) >> (8 * i)); }
  p.update(lens, 16);
  p.finish(tag);
}

bool ct_eq(const uint8_t* a, const uint8_t* b, size_t n) {
  uint8_t d = 0;
  for (size_t i = 0; i < n; ++i) d |= a[i] ^ b[i];
  return d == 0;
}

}  // namespace

void aead_seal(const uint8_t key[kKeyLen], const uint8_t nonce[kNonceLen],
               const uint8_t* aad, size_t aad_len,
               const uint8_t* pt, size_t len, uint8_t* ct, uint8_t tag[kTagLen]) {
  uint8_t otk[64] = {0};
  chacha20_xor(key, 0, nonce, otk, 64, otk);     // blok 0 = klíč Poly1305
  chacha20_xor(key, 1, nonce, pt, len, ct);
  poly_tag(otk, aad, aad_len, ct, len, tag);
  memset(otk, 0, sizeof otk);
}

bool aead_open(const uint8_t key[kKeyLen], const uint8_t nonce[kNonceLen],
               const uint8_t* aad, size_t aad_len,
               const uint8_t* ct, size_t len, const uint8_t tag[kTagLen], uint8_t* pt) {
  uint8_t otk[64] = {0};
  chacha20_xor(key, 0, nonce, otk, 64, otk);
  uint8_t calc[16];
  poly_tag(otk, aad, aad_len, ct, len, calc);
  memset(otk, 0, sizeof otk);
  if (!ct_eq(calc, tag, 16)) return false;
  chacha20_xor(key, 1, nonce, ct, len, pt);
  return true;
}

}  // namespace crypto
}  // namespace sn
