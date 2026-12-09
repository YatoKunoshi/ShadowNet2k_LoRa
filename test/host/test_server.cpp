// SPDX-License-Identifier: GPL-3.0-or-later
// Testy příjmu na serveru: CRC, dedup, ověření šifrovaného payloadu, stav buněk.
#include <stdio.h>
#include <string.h>
#include "http_status.h"
#include "ingest.h"
#include "secure_payload.h"

using namespace sn;
using namespace sn::server;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint8_t g_key[32];

static size_t beacon_frame(uint32_t src_node, uint16_t msg_id, addr_t cell, uint8_t hops, uint8_t* out) {
  BeaconPayload b{cell, ADDR_BROADCAST, hops, 12, 3, 5};
  Frame f{};
  f.h = {MSG_BEACON, 0, 0, 6, cell, ADDR_BROADCAST, src_node, 0, 0, msg_id, kBeaconLen};
  encode_beacon(b, f.payload, sizeof f.payload);
  return encode_frame(f, out, kMaxFrame);
}

int main() {
  for (int i = 0; i < 32; ++i) g_key[i] = uint8_t(i * 3 + 1);

  Ingest in(g_key);
  uint8_t buf[kMaxFrame];

  // 1) Platný beacon → přijat a uložen stav buňky
  addr_t cellA = make_addr(ST_IP_VPN, 1, 1, 1, 1);
  size_t n = beacon_frame(0xA1, 1, cellA, 0, buf);
  CHECK(in.handle(buf, n, 100).verdict == Verdict::ACCEPTED);
  CHECK(in.cells().count(cellA) == 1 && in.cells().at(cellA).status == ST_IP_VPN);
  CHECK(in.cells().at(cellA).hops_to_ip == 0);

  // 2) Duplikát (stejný src_node + msg_id) → zahozen
  CHECK(in.handle(buf, n, 101).verdict == Verdict::DUPLICATE);

  // 3) Poškozené CRC → zahozen
  uint8_t bad[kMaxFrame]; memcpy(bad, buf, n); bad[10] ^= 1; bad[11] ^= 1;
  CHECK(in.handle(bad, n, 102).verdict == Verdict::BAD_FRAME);

  // 4) Šifrovaný DATA se správným klíčem → přijat
  Frame d{};
  d.h = {MSG_DATA, 0, 0, 6, cellA, make_addr(0, 1, 2, 3, 4), 0xB2, 0, 0, 7, 5};
  memcpy(d.payload, "hello", 5);
  Frame enc = d;
  CHECK(seal_frame(g_key, enc));
  uint8_t ebuf[kMaxFrame];
  size_t en = encode_frame(enc, ebuf, sizeof ebuf);
  CHECK(in.handle(ebuf, en, 103).verdict == Verdict::ACCEPTED);

  // 5) Stejný šifrovaný rámec s jiným klíčem → BAD_AUTH
  uint8_t wrong[32]; memcpy(wrong, g_key, 32); wrong[0] ^= 0xFF;
  Ingest in2(wrong);
  CHECK(in2.handle(ebuf, en, 103).verdict == Verdict::BAD_AUTH);

  // 6) Změněná adresa v hlavičce šifrovaného rámce → BAD_AUTH (hlavička je AAD); CRC přepočteno
  {
    Frame x{};
    decode_frame(ebuf, en, x);
    x.h.dst_addr ^= 1;
    uint8_t re[kMaxFrame];
    size_t rn = encode_frame(x, re, sizeof re);
    CHECK(Ingest(g_key).handle(re, rn, 104).verdict == Verdict::BAD_AUTH);
  }

  // 7) Stav sítě v JSON obsahuje přijatou buňku a počty
  const std::string js = in.status_json(110);
  CHECK(js.find("\"accepted\":2") != std::string::npos);
  CHECK(js.find("IP_VPN") != std::string::npos);
  CHECK(js.find("\"age_s\":10") != std::string::npos);

  // 8) HTTP odpovědi
  {
    const std::string js = "{\"ok\":1}";
    std::string r = http_response("GET /status HTTP/1.1", js);
    CHECK(r.rfind("HTTP/1.1 200 OK\r\n", 0) == 0);
    CHECK(r.find("Content-Type: application/json") != std::string::npos);
    CHECK(r.find("Content-Length: 8\r\n") != std::string::npos);
    CHECK(r.size() >= 8 && r.compare(r.size() - 8, 8, js) == 0);
    CHECK(http_response("GET /status?x=1 HTTP/1.1", js).rfind("HTTP/1.1 200", 0) == 0);
    CHECK(http_response("GET / HTTP/1.1", js).rfind("HTTP/1.1 200", 0) == 0);
    CHECK(http_response("GET /nope HTTP/1.1", js).rfind("HTTP/1.1 404", 0) == 0);
    CHECK(http_response("POST /status HTTP/1.1", js).rfind("HTTP/1.1 405", 0) == 0);
    CHECK(http_response("garbage", js).rfind("HTTP/1.1 400", 0) == 0 || http_response("garbage", js).rfind("HTTP/1.1 404", 0) == 0);
    CHECK(http_response("GET /status HTTP/1.1", js).find("Connection: close") != std::string::npos);
  }

  // 9) Parsování klíče z hex
  {
    uint8_t k[32];
    std::string good(64, 'a');
    CHECK(parse_hex_key(good.c_str(), k) && k[0] == 0xAA && k[31] == 0xAA);
    CHECK(!parse_hex_key("abc", k));
    CHECK(!parse_hex_key(std::string(64, 'z').c_str(), k));
    CHECK(!parse_hex_key(nullptr, k));
  }

  printf("server: %s\n", g_fail ? "FAILED" : "all passed");
  return g_fail ? 1 : 0;
}
