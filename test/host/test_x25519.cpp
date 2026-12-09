// SPDX-License-Identifier: GPL-3.0-or-later
// RFC 7748 §5.2 a §6.1 testovací vektory pro X25519.
#include <stdio.h>
#include <string.h>
#include "x25519.h"

using namespace sn::crypto;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static void hex2bin(const char* h, uint8_t* out, size_t n) {
  for (size_t i = 0; i < n; ++i) { unsigned v; sscanf(h + 2 * i, "%2x", &v); out[i] = uint8_t(v); }
}

int main() {
  uint8_t s[32], u[32], out[32], ref[32];
  // RFC 7748 §5.2 vektor 1
  hex2bin("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4", s, 32);
  hex2bin("e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c", u, 32);
  hex2bin("c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552", ref, 32);
  x25519(out, s, u);
  CHECK(memcmp(out, ref, 32) == 0);

  // RFC 7748 §6.1 Alice / Bob
  uint8_t a[32], b[32], A[32], B[32], s1[32], s2[32];
  hex2bin("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a", a, 32);
  hex2bin("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb", b, 32);
  hex2bin("8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a", ref, 32);
  x25519_public(A, a);
  CHECK(memcmp(A, ref, 32) == 0);
  hex2bin("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f", ref, 32);
  x25519_public(B, b);
  CHECK(memcmp(B, ref, 32) == 0);
  CHECK(x25519_shared(s1, a, B) && x25519_shared(s2, b, A));
  CHECK(memcmp(s1, s2, 32) == 0);
  hex2bin("4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742", ref, 32);
  CHECK(memcmp(s1, ref, 32) == 0);

  // Nulový výstup (nízkořádový bod u = 0) musí být odmítnut
  uint8_t zero[32] = {0}, sh[32];
  CHECK(!x25519_shared(sh, a, zero));

  printf("x25519: %s\n", g_fail ? "FAILED" : "all passed");
  return g_fail ? 1 : 0;
}
