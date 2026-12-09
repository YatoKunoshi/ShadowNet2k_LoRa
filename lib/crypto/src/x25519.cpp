// SPDX-License-Identifier: GPL-3.0-or-later
// X25519 podle RFC 7748 §5 (Montgomery ladder).
// Aritmetika GF(2^255-19) v 10 limbech (šířky 26/25 bitů střídavě, ref10 styl) s int64.
// Nepoužívá __int128, takže běží i na 32bitových MCU (ESP32, armhf).
#include "x25519.h"
#include <string.h>

namespace sn {
namespace crypto {
namespace {

typedef int64_t fe[10];

inline int width(int i) { return (i & 1) ? 25 : 26; }
inline int offset(int i) { return (i >> 1) * 51 + ((i & 1) ? 26 : 0); }   // bitová pozice limbu i

// Normalizace: nese přes limby, poslední přenos zpět přes 19 (2^255 ≡ 19).
void carry(fe h) {
  for (int pass = 0; pass < 2; ++pass) {
    for (int i = 0; i < 10; ++i) {
      const int w = width(i);
      const int64_t c = h[i] >> w;           // aritmetický posun (floor)
      h[i] -= c * (int64_t(1) << w);
      if (i < 9) h[i + 1] += c; else h[0] += 19 * c;
    }
  }
}

void fe_frombytes(fe h, const uint8_t s[32]) {
  for (int i = 0; i < 10; ++i) {
    int64_t v = 0;
    const int w = width(i), off = offset(i);
    for (int b = 0; b < w; ++b) {
      const int bit = off + b;
      if (bit < 256) v |= int64_t((s[bit >> 3] >> (bit & 7)) & 1) << b;
    }
    h[i] = v;   // bit 255 se ignoruje (maskováno jako v RFC 7748)
  }
}

void fe_tobytes(uint8_t s[32], const fe in) {
  fe h;
  memcpy(h, in, sizeof h);
  carry(h);
  // plná redukce modulo p (ref10): přičti 19 a zjisti, zda je výsledek ≥ 2^255
  int64_t q = (19 * h[9] + (int64_t(1) << 24)) >> 25;
  for (int i = 0; i < 10; ++i) q = (h[i] + q) >> width(i);
  h[0] += 19 * q;
  for (int i = 0; i < 9; ++i) {
    const int w = width(i);
    const int64_t c = h[i] >> w;
    h[i] -= c * (int64_t(1) << w);
    h[i + 1] += c;
  }
  h[9] &= (int64_t(1) << 25) - 1;
  memset(s, 0, 32);
  for (int i = 0; i < 10; ++i) {
    const int w = width(i), off = offset(i);
    for (int b = 0; b < w; ++b) {
      const int bit = off + b;
      if (bit < 256 && ((h[i] >> b) & 1)) s[bit >> 3] |= uint8_t(1u << (bit & 7));
    }
  }
}

void fe_add(fe h, const fe f, const fe g) {
  for (int i = 0; i < 10; ++i) h[i] = f[i] + g[i];
  carry(h);
}

void fe_sub(fe h, const fe f, const fe g) {
  // přidej 2p, aby byly limby nezáporné: 2p má limby 2^27-38 (i sudé), 2^26-2 (liché)
  static const int64_t twop[10] = {
    0x7FFFFDA, 0x3FFFFFE, 0x7FFFFFE, 0x3FFFFFE, 0x7FFFFFE,
    0x3FFFFFE, 0x7FFFFFE, 0x3FFFFFE, 0x7FFFFFE, 0x3FFFFFE};
  for (int i = 0; i < 10; ++i) h[i] = f[i] + twop[i] - g[i];
  carry(h);
}

void fe_mul(fe h, const fe f, const fe g) {
  int64_t t[10] = {0};
  for (int i = 0; i < 10; ++i) {
    for (int j = 0; j < 10; ++j) {
      int64_t m = f[i] * g[j];
      if ((i & 1) && (j & 1)) m *= 2;          // dvojitý člen při dvou lichých limbech
      const int k = i + j;
      if (k < 10) t[k] += m; else t[k - 10] += 19 * m;
    }
  }
  carry(t);
  memcpy(h, t, sizeof t);
}

void fe_mul121665(fe h, const fe f) {
  for (int i = 0; i < 10; ++i) h[i] = f[i] * 121665;
  carry(h);
}

void fe_sq(fe h, const fe f) { fe_mul(h, f, f); }

void fe_cswap(fe f, fe g, uint64_t b) {
  const int64_t m = -int64_t(b);
  for (int i = 0; i < 10; ++i) { int64_t x = m & (f[i] ^ g[i]); f[i] ^= x; g[i] ^= x; }
}

void fe_invert(fe out, const fe z) {
  // z^(p-2) řetězcem (ref10)
  fe t0, t1, t2, t3;
  fe_sq(t0, z);
  fe_sq(t1, t0); fe_sq(t1, t1);
  fe_mul(t1, z, t1);
  fe_mul(t0, t0, t1);
  fe_sq(t2, t0);
  fe_mul(t1, t1, t2);
  fe_sq(t2, t1); for (int i = 1; i < 5; ++i) fe_sq(t2, t2);
  fe_mul(t1, t2, t1);
  fe_sq(t2, t1); for (int i = 1; i < 10; ++i) fe_sq(t2, t2);
  fe_mul(t2, t2, t1);
  fe_sq(t3, t2); for (int i = 1; i < 20; ++i) fe_sq(t3, t3);
  fe_mul(t2, t3, t2);
  fe_sq(t2, t2); for (int i = 1; i < 10; ++i) fe_sq(t2, t2);
  fe_mul(t1, t2, t1);
  fe_sq(t2, t1); for (int i = 1; i < 50; ++i) fe_sq(t2, t2);
  fe_mul(t2, t2, t1);
  fe_sq(t3, t2); for (int i = 1; i < 100; ++i) fe_sq(t3, t3);
  fe_mul(t2, t3, t2);
  fe_sq(t2, t2); for (int i = 1; i < 50; ++i) fe_sq(t2, t2);
  fe_mul(t1, t2, t1);
  fe_sq(t1, t1); for (int i = 1; i < 5; ++i) fe_sq(t1, t1);
  fe_mul(out, t1, t0);
}

}  // namespace

void x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]) {
  uint8_t k[32];
  memcpy(k, scalar, 32);
  k[0] &= 248; k[31] &= 127; k[31] |= 64;      // clamp (RFC 7748)
  fe x1, x2, z2, x3, z3, tmp0, tmp1;
  fe_frombytes(x1, point);
  memcpy(x3, x1, sizeof x3);
  memset(x2, 0, sizeof x2); x2[0] = 1;
  memset(z2, 0, sizeof z2);
  memset(z3, 0, sizeof z3); z3[0] = 1;

  uint64_t swap = 0;
  for (int t = 254; t >= 0; --t) {
    const uint64_t kt = (k[t >> 3] >> (t & 7)) & 1;
    swap ^= kt;
    fe_cswap(x2, x3, swap);
    fe_cswap(z2, z3, swap);
    swap = kt;

    fe A, AA, B, BB, E, C, D, DA, CB;
    fe_add(A, x2, z2);
    fe_sq(AA, A);
    fe_sub(B, x2, z2);
    fe_sq(BB, B);
    fe_sub(E, AA, BB);
    fe_add(C, x3, z3);
    fe_sub(D, x3, z3);
    fe_mul(DA, D, A);
    fe_mul(CB, C, B);
    fe_add(tmp0, DA, CB);
    fe_sq(x3, tmp0);
    fe_sub(tmp1, DA, CB);
    fe_sq(tmp1, tmp1);
    fe_mul(z3, x1, tmp1);
    fe_mul(x2, AA, BB);
    fe_mul121665(tmp0, E);
    fe_add(tmp0, AA, tmp0);
    fe_mul(z2, E, tmp0);
  }
  fe_cswap(x2, x3, swap);
  fe_cswap(z2, z3, swap);
  fe_invert(z2, z2);
  fe_mul(x2, x2, z2);
  fe_tobytes(out, x2);
}

void x25519_public(uint8_t pub[32], const uint8_t priv[32]) {
  uint8_t base[32] = {9};
  x25519(pub, priv, base);
}

bool x25519_shared(uint8_t shared[32], const uint8_t priv[32], const uint8_t peer[32]) {
  x25519(shared, priv, peer);
  uint8_t acc = 0;
  for (int i = 0; i < 32; ++i) acc |= shared[i];
  return acc != 0;
}

}  // namespace crypto
}  // namespace sn
