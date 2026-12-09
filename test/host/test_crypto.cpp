// SPDX-License-Identifier: GPL-3.0-or-later
// RFC 8439 testovací vektory pro ChaCha20-Poly1305 + odmítnutí změněných dat.
#include <stdio.h>
#include <string.h>
#include "chacha20poly1305.h"

using namespace sn::crypto;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static void hex2bin(const char* h, uint8_t* out, size_t n) {
  for (size_t i = 0; i < n; ++i) { unsigned v; sscanf(h + 2 * i, "%2x", &v); out[i] = uint8_t(v); }
}

int main() {
  // RFC 8439 §2.8.2
  const char* pt_s = "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.";
  const size_t pt_len = strlen(pt_s);
  uint8_t key[32], nonce[12], aad[12], tag[16], tag_ref[16], ct[256], ref[256];
  hex2bin("808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f", key, 32);
  hex2bin("070000004041424344454647", nonce, 12);
  hex2bin("50515253c0c1c2c3c4c5c6c7", aad, 12);
  hex2bin("1ae10b594f09e26a7e902ecbd0600691", tag_ref, 16);
  aead_seal(key, nonce, aad, 12, (const uint8_t*)pt_s, pt_len, ct, tag);
  CHECK(memcmp(tag, tag_ref, 16) == 0);
  hex2bin("d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d63dbea45e8ca9671282fafb69da92728b1a71de0a9e060b2905d6a5b67ecd3b3692ddbd7f2d778b8c9803aee328091b58fab324e4fad675945585808b4831d7bc3ff4def08e4b7a9de576d26586cec64b6116", ref, pt_len);
  CHECK(memcmp(ct, ref, pt_len) == 0);

  uint8_t dec[256];
  CHECK(aead_open(key, nonce, aad, 12, ct, pt_len, tag_ref, dec));
  CHECK(memcmp(dec, pt_s, pt_len) == 0);

  // Odmítnutí: změněný bajt šifrotextu, AAD, tag, délka
  uint8_t bad[256]; memcpy(bad, ct, pt_len); bad[5] ^= 1;
  CHECK(!aead_open(key, nonce, aad, 12, bad, pt_len, tag_ref, dec));
  uint8_t aad2[12]; memcpy(aad2, aad, 12); aad2[0] ^= 1;
  CHECK(!aead_open(key, nonce, aad2, 12, ct, pt_len, tag_ref, dec));
  uint8_t tg[16]; memcpy(tg, tag_ref, 16); tg[15] ^= 0x80;
  CHECK(!aead_open(key, nonce, aad, 12, ct, pt_len, tg, dec));
  CHECK(!aead_open(key, nonce, aad, 12, ct, pt_len - 1, tag_ref, dec));

  // Prázdná zpráva a krátké délky (testuje Poly1305 zarovnání)
  for (size_t n = 0; n <= 70; ++n) {
    uint8_t p[80], c[80], t[16], d[80];
    for (size_t i = 0; i < n; ++i) p[i] = uint8_t(i * 7);
    aead_seal(key, nonce, aad, n % 13, p, n, c, t);
    CHECK(aead_open(key, nonce, aad, n % 13, c, n, t, d));
    CHECK(memcmp(d, p, n) == 0);
  }
  printf("crypto: %s\n", g_fail ? "FAILED" : "all passed");
  return g_fail ? 1 : 0;
}
