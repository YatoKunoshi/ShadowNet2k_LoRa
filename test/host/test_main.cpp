// SPDX-License-Identifier: GPL-3.0-or-later
// Nativní testy společného jádra (bez hardwaru). Spuštění: make -C test/host
#include <stdio.h>
#include <string.h>
#include "mesh_core.h"

using namespace sn;
static int g_fail = 0, g_pass = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static void test_addr() {
  addr_t a = make_addr(ST_ESPNOW_LR_2, 0xC, 0x0A, 0x0B, 0x0C);
  CHECK(a == 0x3C0A0B0Cu);
  CHECK(get_status(a) == ST_ESPNOW_LR_2);
  CHECK(get_geo_id(a) == 0xC);
  CHECK(get_site_id(a) == 0x0A0B0C);
  CHECK(get_sector(a) == 0x0A && get_subsector(a) == 0x0B && get_cell_leaf(a) == 0x0C);
  CHECK(route_key(with_status(a, ST_ISLAND)) == route_key(a));
  CHECK(get_status(with_status(a, ST_ISLAND)) == ST_ISLAND);
  CHECK(is_special(ADDR_ISLAND_BEACON) && is_broadcast(ADDR_BROADCAST));
  CHECK(is_local_site(make_addr_site(ST_IP_VPN, 1, SITE_LOCAL)));
  CHECK(hierarchy_match(make_addr(0, 1, 2, 3, 4), make_addr(5, 1, 2, 9, 9)) == 2);
  CHECK(hierarchy_match(make_addr(0, 1, 2, 3, 4), make_addr(5, 2, 2, 3, 4)) == 0);
  CHECK(espnow_status_for_hops(4) == ST_ESPNOW_LR_4 && espnow_status_for_hops(5) == ST_ISLAND);
}

static void test_frame() {
  Frame f; f.h = {MSG_DATA, FF_ACK_REQ, 1, 6, 0x1C010203u, 0x2C040506u, 0xDEADBEEF, 0x11, 0x22, 777, 5};
  memcpy(f.payload, "hello", 5);
  uint8_t buf[kMaxFrame];
  size_t n = encode_frame(f, buf, sizeof buf);
  CHECK(n == kHeaderLen + 5 + kCrcLen);
  Frame g;
  CHECK(decode_frame(buf, n, g) == DEC_OK);
  CHECK(g.h.src_addr == 0x1C010203u && g.h.dst_addr == 0x2C040506u && g.h.msg_id == 777);
  CHECK(g.h.dst_node == 0x11 && g.h.via_node == 0x22);
  HeartbeatPayload hp{0x1C000001u, 2, 99, 0xABCD}, hq{}; uint8_t hb[kHeartbeatLen];
  CHECK(encode_heartbeat(hp, hb, sizeof hb) && decode_heartbeat(hb, sizeof hb, hq) && hq.parent_node == 0xABCD && hq.hops_to_ip == 2);
  CHECK(g.h.payload_len == 5 && memcmp(g.payload, "hello", 5) == 0);
  buf[8] ^= 1;
  CHECK(decode_frame(buf, n, g) == DEC_CRC);
  CHECK(decode_frame(buf, 5, g) == DEC_SHORT);
  FrameHeader h{}; h.hop_count = 5; h.hop_limit = 6; CHECK(can_forward(h));
  h.hop_count = 6; CHECK(!can_forward(h));

  BeaconPayload b{make_addr(ST_ISLAND, 3, 1, 1, 1), ADDR_ISLAND_BEACON, 0xFF, 42, 3, 60}, c{};
  uint8_t bb[kBeaconLen];
  CHECK(encode_beacon(b, bb, sizeof bb) == kBeaconLen);
  CHECK(decode_beacon(bb, sizeof bb, c) && beacon_is_island(c) && c.toa_used_pct == 42);
}

static void test_toa() {
  LoRaModem m; m.sf = 7; m.bw_hz = 125000; m.cr = 1; m.preamble = 8;
  uint32_t t = lora_time_on_air_us(m, 20);   // Semtech kalkulačka: 56.58 ms
  CHECK(t > 56000 && t < 57000);
  m.sf = 12;                                 // SF12 / 20 B ≈ 1318.9 ms (LDRO)
  t = lora_time_on_air_us(m, 20);
  CHECK(t > 1310000 && t < 1330000);

  ToaBudget bud(100, 60000, 10);             // 10 % z 60 s = 6 s; běžný provoz 5.4 s
  CHECK(bud.budget_us() == 6000000u);
  uint32_t now = 1000; int sent = 0;
  while (bud.can_transmit(500000, now)) { bud.commit(500000, now); ++sent; now += 10; }
  CHECK(sent == 10);                          // 10 × 0.5 s = 5 s ≤ 5.4 s, 11. by přesáhl
  CHECK(bud.can_transmit(500000, now, true)); // nouzová rezerva
  CHECK(bud.wait_hint_ms(500000, now) > 0);
  CHECK(bud.can_transmit(500000, now + 61000)); // okno odjelo
  CHECK(bud.used_pct(now + 61000) == 0);
}

static void test_dedup() {
  DedupCache<8> d(1000);
  CHECK(!d.seen_or_insert(1, 10, 0));
  CHECK(d.seen_or_insert(1, 10, 500));
  CHECK(!d.seen_or_insert(2, 10, 500));
  CHECK(!d.seen_or_insert(1, 10, 2000));     // expirováno
}

static void test_routing() {
  ReachabilityTable rt(60000);
  addr_t me = make_addr(ST_ESPNOW_LR_1, 1, 0x10, 0x20, 0x01);
  uint8_t mac[6] = {1, 2, 3, 4, 5, 6};
  rt.upsert(100, mac, make_addr(ST_IP_VPN, 1, 0x10, 0x20, 0x02), IF_ESPNOW, -70, 5, 0, 0);
  rt.upsert(101, mac, make_addr(ST_ESPNOW_LR_3, 1, 0x10, 0x30, 0x01), IF_ESPNOW, -60, 5, 3, 0);
  rt.upsert(102, mac, make_addr(ST_ESPNOW_LR_4, 1, 0x11, 0x00, 0x01), IF_ESPNOW, -50, 5, 4, 0);
  CHECK(rt.best_uplink(IF_ESPNOW, 3, 10)->node_id == 100);
  CHECK(rt.route(make_addr(0, 1, 0x10, 0x20, 0x01), me, true).kind == RT_LOCAL);
  CHECK(rt.route(make_addr_site(0, 1, SITE_LOCAL), me, true).kind == RT_LOCAL);
  auto r = rt.route(make_addr(0, 1, 0x10, 0x20, 0x02), me, true);
  CHECK(r.kind == RT_NEIGHBOR && r.via->node_id == 100);
  r = rt.route(make_addr(0, 1, 0x10, 0x30, 0x77), me, true);
  CHECK(r.kind == RT_NEIGHBOR && r.via->node_id == 101);   // shoda na podsektor
  CHECK(rt.route(make_addr(0, 9, 1, 1, 1), me, true).kind == RT_UPLINK);
  CHECK(rt.route(make_addr(0, 9, 1, 1, 1), me, false).kind == RT_DROP); // ostrov
  // zpětné učení: buňka 0x05.. je dosažitelná přes souseda 101 (víc skoků daleko)
  rt.learn_route(make_addr(ST_ESPNOW_LR_4, 1, 0x05, 0x06, 0x07), 101, IF_ESPNOW, 100);
  r = rt.route(make_addr(0, 1, 0x05, 0x06, 0x07), me, true);
  CHECK(r.kind == RT_NEIGHBOR && r.via->node_id == 101);
  rt.expire(70000);
  CHECK(rt.count() == 0);
}

// Fáze 4: scénář výpadků IP → ESP-NOW LR → LoRa repeater → ostrov → zpět
static void test_fsm_failover() {
  FsmConfig cfg; CellFsm fsm(cfg);
  LinkObservations o; uint32_t t = 0;
  fsm.begin(t);
  o.w5500_present = true; o.ip_link_up = true; o.ip_hb_ms = 100;
  t = 200; CHECK(fsm.update(o, t) && fsm.mode() == MODE_IP_VPN && fsm.status_nibble() == ST_IP_VPN);

  // výpadek W5500 / heartbeatu, k dispozici ESP-NOW rodič se 2 skoky
  o.ip_link_up = false; o.lr_parent_hops = 2;
  for (t = 1000; t < 20000; t += 500) { o.lr_hb_ms = t; fsm.update(o, t); }
  CHECK(fsm.mode() == MODE_ESPNOW_LR && fsm.espnow_hops() == 3 && fsm.status_nibble() == ST_ESPNOW_LR_3);

  // rodič má 4 skoky → my bychom měli 5 > strop → nesmí se použít
  o.lr_parent_hops = 4; o.lora_uplink_beacon_ms = t;
  for (uint32_t e = t + 5000; t < e; t += 500) { o.lr_hb_ms = t; o.lora_uplink_beacon_ms = t; fsm.update(o, t); }
  CHECK(fsm.mode() == MODE_LORA_REPEATER && fsm.status_nibble() == ST_LORA_REPEATER);

  // ztráta i sousední 868 MHz buňky → ostrov
  uint32_t last = o.lora_uplink_beacon_ms;
  for (uint32_t e = last + cfg.lora_beacon_timeout_ms + 10000; t < e; t += 1000) fsm.update(o, t);
  CHECK(fsm.mode() == MODE_ISLAND && !fsm.has_global_path() && fsm.hops_to_ip() == 0xFF);

  // anti-flap: IP blikne kratší dobu než hold_up → zůstat v ostrově
  uint32_t trans = fsm.transitions();
  o.ip_link_up = true;
  for (uint32_t e = t + 4000; t < e; t += 500) { o.ip_hb_ms = t; fsm.update(o, t); }
  o.ip_link_up = false;
  for (uint32_t e = t + 20000; t < e; t += 500) fsm.update(o, t);
  CHECK(fsm.mode() == MODE_ISLAND && fsm.transitions() == trans);

  // stabilní IP → návrat
  o.ip_link_up = true;
  for (uint32_t e = t + 15000; t < e; t += 500) { o.ip_hb_ms = t; fsm.update(o, t); }
  CHECK(fsm.mode() == MODE_IP_VPN);
}

static void test_boot_rx_first() {
  CellFsm fsm; LinkObservations o; fsm.begin(0);
  CHECK(!fsm.update(o, 1000) && fsm.mode() == MODE_BOOT);   // ještě posloucháme
  CHECK(fsm.update(o, 9000) && fsm.mode() == MODE_ISLAND);
}

static void test_cell_select() {
  CellSelector s(6, 10000);
  BeaconPayload isl{make_addr(ST_ISLAND, 1, 1, 1, 1), ADDR_ISLAND_BEACON, 0xFF, 0, 0, 60};
  BeaconPayload con{make_addr(ST_IP_VPN, 1, 1, 1, 2), 0, 0, 0, 0, 60};
  s.on_beacon(1, isl, -60, 8, 0);
  CHECK(s.evaluate(0) && s.current()->node_id == 1);
  s.on_beacon(2, con, -75, 5, 100);            // slabší, ale s uplinkem (+20)
  CHECK(s.evaluate(100) && s.current()->node_id == 2);
  s.on_beacon(1, isl, -55, 8, 200);            // drobné zlepšení < hystereze
  CHECK(!s.evaluate(200));
  CHECK(s.evaluate(20000) == false && s.current() == nullptr); // vše ztraceno
}

// Fáze 4: lokální provoz v ostrově nesmí překročit 10 % ToA ani při zahlcení
static void test_island_load() {
  LoRaModem m; m.sf = 9;
  ToaBudget bud(100, 3600000UL, 10);
  uint64_t total = 0; uint32_t sent = 0, deferred = 0;
  for (uint32_t t = 0; t < 2 * 3600000UL; t += 1000) {      // pokus o rámec každou sekundu, 2 h
    uint32_t toa = lora_time_on_air_us(m, 60);
    if (bud.can_transmit(toa, t)) { bud.commit(toa, t); total += toa; ++sent; } else ++deferred;
    if (bud.used_us(t) > bud.budget_us()) { ++g_fail; printf("FAIL ToA over budget at %u\n", t); break; }
  }
  CHECK(sent > 0 && deferred > 0);
  printf("  island load: sent=%u deferred=%u avg duty=%.2f %%\n", sent, deferred, total / 72000000.0);
}

int main() {
  test_addr(); test_frame(); test_toa(); test_dedup(); test_routing();
  test_fsm_failover(); test_boot_rx_first(); test_cell_select(); test_island_load();
  printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
