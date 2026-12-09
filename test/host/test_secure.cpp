// SPDX-License-Identifier: GPL-3.0-or-later
// Testy #8: SHA-256/HMAC/HKDF vektory, šifrování payloadu s hlavičkou jako AAD.
#include <stdio.h>
#include <string.h>
#include "sha256.h"
#include "secure_payload.h"
#include "x25519.h"

using namespace sn;
using namespace sn::crypto;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static void hex2bin(const char* h, uint8_t* out, size_t n) {
  for (size_t i = 0; i < n; ++i) { unsigned v; sscanf(h + 2 * i, "%2x", &v); out[i] = uint8_t(v); }
}

int main() {
  uint8_t d[32], ref[64];
  // FIPS 180-4: SHA-256("abc") a prázdný řetězec
  sha256((const uint8_t*)"abc", 3, d);
  hex2bin("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", ref, 32);
  CHECK(memcmp(d, ref, 32) == 0);
  sha256((const uint8_t*)"", 0, d);
  hex2bin("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", ref, 32);
  CHECK(memcmp(d, ref, 32) == 0);
  // 56 B zpráva (přelom bloku v paddingu)
  sha256((const uint8_t*)"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56, d);
  hex2bin("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", ref, 32);
  CHECK(memcmp(d, ref, 32) == 0);

  // RFC 4231 test case 1 (HMAC-SHA256)
  uint8_t key[20]; memset(key, 0x0b, 20);
  hmac_sha256(key, 20, (const uint8_t*)"Hi There", 8, d);
  hex2bin("b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7", ref, 32);
  CHECK(memcmp(d, ref, 32) == 0);

  // RFC 5869 test case 1 (HKDF-SHA256)
  uint8_t ikm[22]; memset(ikm, 0x0b, 22);
  uint8_t salt[13]; for (int i = 0; i < 13; ++i) salt[i] = uint8_t(i);
  uint8_t info[10]; for (int i = 0; i < 10; ++i) info[i] = uint8_t(0xf0 + i);
  uint8_t okm[42];
  hkdf_sha256(salt, 13, ikm, 22, info, 10, okm, 42);
  hex2bin("3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865", ref, 42);
  CHECK(memcmp(okm, ref, 42) == 0);

  // Dvě strany: X25519 → HKDF → shodný klíč relace
  uint8_t a[32], b[32], A[32], B[32], sa[32], sb[32], ka[32], kb[32];
  hex2bin("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a", a, 32);
  hex2bin("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb", b, 32);
  x25519_public(A, a); x25519_public(B, b);
  CHECK(x25519_shared(sa, a, B) && x25519_shared(sb, b, A));
  const uint8_t salt2[4] = {1, 2, 3, 4};
  derive_session_key(sa, salt2, 4, "ptp", ka);
  derive_session_key(sb, salt2, 4, "ptp", kb);
  CHECK(memcmp(ka, kb, 32) == 0);
  uint8_t kc[32];
  derive_session_key(sa, salt2, 4, "client-server", kc);
  CHECK(memcmp(ka, kc, 32) != 0);          // odlišné směry → odlišné klíče

  // Šifrování payloadu: round-trip a změna hlavičky (AAD)
  Frame f{};
  f.h = {MSG_DATA, FF_ACK_REQ, 0, 6, 0x1C010203u, 0x2C040506u, 0xDEADBEEF, 0x11, 0x22, 777, 5};
  memcpy(f.payload, "hello", 5);
  Frame g = f;
  CHECK(seal_frame(ka, g));
  CHECK(g.h.flags & FF_ENCRYPTED);
  CHECK(g.h.payload_len == 5 + kSecureTagLen);
  CHECK(memcmp(g.payload, "hello", 5) != 0);     // není čitelné
  CHECK(g.h.src_addr == f.h.src_addr && g.h.dst_addr == f.h.dst_addr);   // hlavička čitelná

  Frame ok = g;
  CHECK(open_frame(ka, ok));
  CHECK(ok.h.payload_len == 5 && memcmp(ok.payload, "hello", 5) == 0);
  CHECK(!(ok.h.flags & FF_ENCRYPTED));

  // Přeposlání mění hop_count: nesmí rozbít ověření
  Frame hop = g; hop.h.hop_count = 3;
  CHECK(open_frame(ka, hop));

  // Odmítnutí: špatný klíč, změněný payload, změněná hlavička (adresa, msg_id, flags)
  Frame bad = g; bad.payload[0] ^= 1;
  CHECK(!open_frame(ka, bad));
  bad = g; bad.h.dst_addr ^= 1;
  CHECK(!open_frame(ka, bad));
  bad = g; bad.h.msg_id ^= 1;
  CHECK(!open_frame(ka, bad));
  bad = g; bad.h.src_node ^= 1;
  CHECK(!open_frame(ka, bad));
  CHECK(!open_frame(kc, g));
  // Nešifrovaný rámec se nesmí tvářit jako šifrovaný
  CHECK(!open_frame(ka, f));

  printf("secure: %s\n", g_fail ? "FAILED" : "all passed");
  return g_fail ? 1 : 0;
}
