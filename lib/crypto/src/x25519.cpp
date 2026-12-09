// SPDX-License-Identifier: GPL-3.0-or-later
// Implementace podle RFC 7748 §5 (Montgomery ladder), field GF(2^255-19) v 5 limbech po 51 bitech.
#include "x25519.h"
#include <string.h>

namespace sn {
namespace crypto {
namespace {

typedef uint64_t fe[5];
typedef unsigned __int128 u128;
static const uint64_t MASK51 = (1ULL << 51) - 1;

void fe_frombytes(fe h, const uint8_t s[32]) {
  uint64_t w[4];
  for (int i = 0; i < 4; ++i) {
    w[i] = 0;
    for (int j = 0; j < 8; ++j) w[i] |= uint64_t(s[8 * i + j]) << (8 * j);
  }
  w[3] &= 0x7fffffffffffffffULL;   // maskuje bit 255
  h[0] = w[0] & MASK51;
  h[1] = ((w[0] >> 51) | (w[1] << 13)) & MASK51;
  h[2] = ((w[1] >> 38) | (w[2] << 26)) & MASK51;
  h[3] = ((w[2] >> 25) | (w[3] << 39)) & MASK51;
  h[4] = (w[3] >> 12) & MASK51;
}

void fe_carry(fe h) {
  uint64_t c;
  c = h[0] >> 51; h[0] &= MASK51; h[1] += c;
  c = h[1] >> 51; h[1] &= MASK51; h[2] += c;
  c = h[2] >> 51; h[2] &= MASK51; h[3] += c;
  c = h[3] >> 51; h[3] &= MASK51; h[4] += c;
  c = h[4] >> 51; h[4] &= MASK51; h[0] += c * 19;
  c = h[0] >> 51; h[0] &= MASK51; h[1] += c;
}

void fe_add(fe h, const fe f, const fe g) { for (int i = 0; i < 5; ++i) h[i] = f[i] + g[i]; }

void fe_sub(fe h, const fe f, const fe g) {
  // přidej 2p, aby výsledky nebyly záporné
  h[0] = f[0] + 0xfffffffffffdaULL - g[0];
  h[1] = f[1] + 0xffffffffffffeULL - g[1];
  h[2] = f[2] + 0xffffffffffffeULL - g[2];
  h[3] = f[3] + 0xffffffffffffeULL - g[3];
  h[4] = f[4] + 0xffffffffffffeULL - g[4];
}

void fe_mul(fe h, const fe f, const fe g) {
  uint64_t g19[5] = {g[0], g[1] * 19, g[2] * 19, g[3] * 19, g[4] * 19};
  u128 r0 = (u128)f[0] * g[0] + (u128)f[1] * g19[4] + (u128)f[2] * g19[3] + (u128)f[3] * g19[2] + (u128)f[4] * g19[1];
  u128 r1 = (u128)f[0] * g[1] + (u128)f[1] * g[0] + (u128)f[2] * g19[4] + (u128)f[3] * g19[3] + (u128)f[4] * g19[2];
  u128 r2 = (u128)f[0] * g[2] + (u128)f[1] * g[1] + (u128)f[2] * g[0] + (u128)f[3] * g19[4] + (u128)f[4] * g19[3];
  u128 r3 = (u128)f[0] * g[3] + (u128)f[1] * g[2] + (u128)f[2] * g[1] + (u128)f[3] * g[0] + (u128)f[4] * g19[4];
  u128 r4 = (u128)f[0] * g[4] + (u128)f[1] * g[3] + (u128)f[2] * g[2] + (u128)f[3] * g[1] + (u128)f[4] * g[0];
  uint64_t c;
  c = (uint64_t)(r0 >> 51); r1 += c; h[0] = (uint64_t)r0 & MASK51;
  c = (uint64_t)(r1 >> 51); r2 += c; h[1] = (uint64_t)r1 & MASK51;
  c = (uint64_t)(r2 >> 51); r3 += c; h[2] = (uint64_t)r2 & MASK51;
  c = (uint64_t)(r3 >> 51); r4 += c; h[3] = (uint64_t)r3 & MASK51;
  c = (uint64_t)(r4 >> 51); h[4] = (uint64_t)r4 & MASK51;
  h[0] += c * 19;
  c = h[0] >> 51; h[0] &= MASK51; h[1] += c;
}

void fe_sq(fe h, const fe f) { fe_mul(h, f, f); }

void fe_mul121665(fe h, const fe f) {
  uint64_t c = 0;
  for (int i = 0; i < 5; ++i) {
    u128 t = (u128)f[i] * 121665 + c;
    h[i] = (uint64_t)t & MASK51;
    c = (uint64_t)(t >> 51);
  }
  h[0] += c * 19;
  c = h[0] >> 51; h[0] &= MASK51; h[1] += c;
}

void fe_cswap(fe f, fe g, uint64_t b) {
  uint64_t m = 0 - b;
  for (int i = 0; i < 5; ++i) { uint64_t x = m & (f[i] ^ g[i]); f[i] ^= x; g[i] ^= x; }
}

void fe_invert(fe out, const fe z) {
  // z^(p-2) s řetězcem sčítání (ref10)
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

void fe_tobytes(uint8_t s[32], const fe h0) {
  fe h;
  memcpy(h, h0, sizeof h);
  fe_carry(h); fe_carry(h);
  // plná redukce: přičti 19, zjisti, zda ≥ 2^255
  uint64_t q = (h[0] + 19) >> 51;
  q = (h[1] + q) >> 51; q = (h[2] + q) >> 51; q = (h[3] + q) >> 51; q = (h[4] + q) >> 51;
  h[0] += 19 * q;
  uint64_t c;
  c = h[0] >> 51; h[0] &= MASK51; h[1] += c;
  c = h[1] >> 51; h[1] &= MASK51; h[2] += c;
  c = h[2] >> 51; h[2] &= MASK51; h[3] += c;
  c = h[3] >> 51; h[3] &= MASK51; h[4] += c;
  h[4] &= MASK51;
  uint64_t w0 = h[0] | (h[1] << 51);
  uint64_t w1 = (h[1] >> 13) | (h[2] << 38);
  uint64_t w2 = (h[2] >> 26) | (h[3] << 25);
  uint64_t w3 = (h[3] >> 39) | (h[4] << 12);
  uint64_t w[4] = {w0, w1, w2, w3};
  for (int i = 0; i < 4; ++i) for (int j = 0; j < 8; ++j) s[8 * i + j] = uint8_t(w[i] >> (8 * j));
}

}  // namespace

void x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]) {
  uint8_t k[32];
  memcpy(k, scalar, 32);
  k[0] &= 248; k[31] &= 127; k[31] |= 64;      // clamp (RFC 7748)
  fe x1, x2, z2, x3, z3, tmp0, tmp1;
  fe_frombytes(x1, point);
  fe_frombytes(x3, point);
  memset(x2, 0, sizeof x2); x2[0] = 1;
  memset(z2, 0, sizeof z2);
  memset(z3, 0, sizeof z3); z3[0] = 1;

  uint64_t swap = 0;
  for (int t = 254; t >= 0; --t) {
    uint64_t kt = (k[t >> 3] >> (t & 7)) & 1;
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
