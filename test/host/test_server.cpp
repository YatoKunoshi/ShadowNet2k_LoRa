// SPDX-License-Identifier: GPL-3.0-or-later
// Testy serveru: příjem (CRC, dedup, ověření payloadu), stav buněk, feed,
// RSS a mini web (escapování), HTTP routování a parsování klíče.
#include <stdio.h>
#include <string.h>
#include <string>
#include "http_status.h"
#include "ingest.h"
#include "secure_payload.h"
#include "web.h"

using namespace sn;
using namespace sn::server;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint8_t g_key[32];

static Site site_with(const std::string& js) {
  return Site{js, "<rss/>", "<html>ok</html>"};
}

static size_t beacon_frame(uint32_t src_node, uint16_t msg_id, addr_t cell, uint8_t hops, uint8_t* out) {
  BeaconPayload b{cell, ADDR_BROADCAST, hops, 12, 3, 5};
  Frame f{};
  f.h = {MSG_BEACON, 0, 0, 6, cell, ADDR_BROADCAST, src_node, 0, 0, msg_id, kBeaconLen};
  encode_beacon(b, f.payload, sizeof f.payload);
  return encode_frame(f, out, kMaxFrame);
}

static size_t data_frame(uint32_t src_node, uint16_t msg_id, const char* text, uint8_t* out) {
  Frame d{};
  const size_t n = strlen(text);
  d.h = {MSG_DATA, 0, 0, 6, make_addr(ST_IP_VPN, 1, 1, 1, 1), make_addr(0, 1, 2, 3, 4), src_node, 0, 0, msg_id, uint8_t(n)};
  memcpy(d.payload, text, n);
  Frame enc = d;
  if (!seal_frame(g_key, enc)) return 0;
  return encode_frame(enc, out, kMaxFrame);
}

int main() {
  for (int i = 0; i < 32; ++i) g_key[i] = uint8_t(i * 3 + 1);
  uint8_t buf[kMaxFrame];

  // 1) Platný beacon → přijat a uložen stav buňky
  Ingest in(g_key);
  addr_t cellA = make_addr(ST_IP_VPN, 1, 1, 1, 1);
  size_t n = beacon_frame(0xA1, 1, cellA, 0, buf);
  CHECK(in.handle(buf, n, 100).verdict == Verdict::ACCEPTED);
  CHECK(in.cells().count(cellA) == 1 && in.cells().at(cellA).status == ST_IP_VPN);
  CHECK(in.cells().at(cellA).hops_to_ip == 0);

  // 2) Duplikát → zahozen
  CHECK(in.handle(buf, n, 101).verdict == Verdict::DUPLICATE);

  // 3) Poškozené CRC → zahozen
  uint8_t bad[kMaxFrame];
  memcpy(bad, buf, n);
  bad[10] ^= 1;
  bad[11] ^= 1;
  CHECK(in.handle(bad, n, 102).verdict == Verdict::BAD_FRAME);

  // 4) Šifrovaný DATA se správným klíčem → přijat a uložen do feedu
  uint8_t ebuf[kMaxFrame];
  size_t en = data_frame(0xB2, 7, "hello", ebuf);
  CHECK(en > 0);
  CHECK(in.handle(ebuf, en, 103).verdict == Verdict::ACCEPTED);
  CHECK(in.feed().size() == 1 && in.feed().front().text == "hello");

  // 5) Stejný rámec s jiným klíčem → BAD_AUTH
  uint8_t wrong[32];
  memcpy(wrong, g_key, 32);
  wrong[0] ^= 0xFF;
  Ingest in2(wrong);
  CHECK(in2.handle(ebuf, en, 103).verdict == Verdict::BAD_AUTH);

  // 6) Změněná adresa v hlavičce šifrovaného rámce → BAD_AUTH (hlavička je AAD)
  {
    Frame x{};
    decode_frame(ebuf, en, x);
    x.h.dst_addr ^= 1;
    uint8_t re[kMaxFrame];
    size_t rn = encode_frame(x, re, sizeof re);
    CHECK(Ingest(g_key).handle(re, rn, 104).verdict == Verdict::BAD_AUTH);
  }

  // 7) Stav sítě v JSON
  const std::string js = in.status_json(110);
  CHECK(js.find("\"accepted\":2") != std::string::npos);
  CHECK(js.find("IP_VPN") != std::string::npos);
  CHECK(js.find("\"age_s\":10") != std::string::npos);

  // 8) HTTP odpovědi
  {
    const std::string body = "{\"ok\":1}";
    const Site s = site_with(body);
    std::string r = http_response("GET /status HTTP/1.1", s);
    CHECK(r.rfind("HTTP/1.1 200 OK\r\n", 0) == 0);
    CHECK(r.find("Content-Type: application/json") != std::string::npos);
    CHECK(r.find("Content-Length: 8\r\n") != std::string::npos);
    CHECK(r.size() >= 8 && r.compare(r.size() - 8, 8, body) == 0);
    CHECK(r.find("Connection: close") != std::string::npos);
    CHECK(http_response("GET /status?x=1 HTTP/1.1", s).rfind("HTTP/1.1 200", 0) == 0);
    CHECK(http_response("GET / HTTP/1.1", s).rfind("HTTP/1.1 200", 0) == 0);
    CHECK(http_response("GET / HTTP/1.1", s).find("text/html") != std::string::npos);
    CHECK(http_response("GET /nope HTTP/1.1", s).rfind("HTTP/1.1 404", 0) == 0);
    CHECK(http_response("POST /status HTTP/1.1", s).rfind("HTTP/1.1 405", 0) == 0);
    CHECK(http_response("garbage", s).rfind("HTTP/1.1 400", 0) == 0);
  }

  // 9) Klíč z hex
  {
    uint8_t k[32];
    std::string good(64, 'a');
    CHECK(parse_hex_key(good.c_str(), k) && k[0] == 0xAA && k[31] == 0xAA);
    CHECK(!parse_hex_key("abc", k));
    CHECK(!parse_hex_key(std::string(64, 'z').c_str(), k));
    CHECK(!parse_hex_key(nullptr, k));
  }

  // 10) RSS a mini web: escapování, datum, položky feedu
  {
    CHECK(xml_escape("<a&'\"b>") == "&lt;a&amp;&apos;&quot;b&gt;");
    CHECK(xml_escape(std::string("x\x01y")) == "xy");
    CHECK(rfc822_utc(0) == "Thu, 01 Jan 1970 00:00:00 +0000");

    Ingest fi(g_key);
    uint8_t db[kMaxFrame];
    size_t dn = data_frame(0xC3, 9, "<b>hi</b>", db);
    CHECK(dn > 0);
    CHECK(fi.handle(db, dn, 500).verdict == Verdict::ACCEPTED);

    const std::string rss = rss_feed(fi.feed(), 510);
    CHECK(rss.find("<rss version=\"2.0\">") != std::string::npos);
    CHECK(rss.find("&lt;b&gt;hi&lt;/b&gt;") != std::string::npos);
    CHECK(rss.find("<b>hi") == std::string::npos);

    const std::string html = status_html(fi, 510);
    CHECK(html.find("&lt;b&gt;hi") != std::string::npos);
    CHECK(html.find("<b>hi") == std::string::npos);

    const Site s{fi.status_json(510), rss, html};
    CHECK(http_response("GET /rss.xml HTTP/1.1", s).find("Content-Type: application/rss+xml") != std::string::npos);
    CHECK(http_response("GET /rss.xml HTTP/1.1", s).rfind("HTTP/1.1 200", 0) == 0);
  }

  // 11) Heartbeat: stav buňky z heartbeatu, poškozená délka → BAD_FRAME
  {
    Ingest hi(g_key);
    const addr_t cellB = make_addr(ST_LORA_REPEATER, 2, 3, 4, 5);
    HeartbeatPayload hb{cellB, 2, 77, 0xD4};
    Frame h{};
    h.h = {MSG_HEARTBEAT, 0, 0, 6, cellB, ADDR_BROADCAST, 0xD4, 0, 0, 11, kHeartbeatLen};
    encode_heartbeat(hb, h.payload, sizeof h.payload);
    uint8_t hbuf[kMaxFrame];
    size_t hn = encode_frame(h, hbuf, sizeof hbuf);
    CHECK(hi.handle(hbuf, hn, 200).verdict == Verdict::ACCEPTED);
    CHECK(hi.cells().count(cellB) == 1);
    const CellRecord& rb = hi.cells().at(cellB);
    CHECK(rb.status == ST_LORA_REPEATER);
    CHECK(rb.hops_to_ip == 2 && rb.hb_seq == 77 && rb.parent_node == 0xD4);
    CHECK(rb.heartbeats == 1);
    CHECK(hi.status_json(205).find("\"heartbeats\":1") != std::string::npos);

    // Heartbeat se špatnou délkou
    Frame h2 = h;
    h2.h.payload_len = 5;
    h2.h.msg_id = 12;
    uint8_t hbuf2[kMaxFrame];
    size_t hn2 = encode_frame(h2, hbuf2, sizeof hbuf2);
    CHECK(hi.handle(hbuf2, hn2, 201).verdict == Verdict::BAD_FRAME);
  }

  printf("server: %s\n", g_fail ? "FAILED" : "all passed");
  return g_fail ? 1 : 0;
}
