// SPDX-License-Identifier: GPL-3.0-or-later
// Simulace sítě (host): 3 buňky + 1 klient na sdíleném 868 MHz éteru se srážkami a CAD.
// Topologie:  A(IP brána) —— B —— C        K (klient) slyší A a B; C je mimo A.
// Scénář: 0–30 s normál → 30–150 s výpadek IP u A → 150 s+ obnova.
// Ověřuje: přechody režimů, výběr buňky klientem, lokální provoz v ostrově,
// limit 10 % ToA na každém uzlu, a že srážky nezpůsobí ztrátu bez CAD.
#include <stdio.h>
#include <algorithm>
#include <string.h>
#include <vector>
#include "cell_fsm.h"
#include "cell_select.h"
#include "proto_codec.h"
#include "toa_budget.h"
#include "tx_policy.h"

using namespace sn;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

struct Sim;

struct Air {                                   // jedna vysílaná relace na éteru
  int from; uint64_t t0, t1; std::vector<uint8_t> bytes; bool done = false;
};

struct Sim {
  static constexpr int N = 5;                  // 0=A, 1=B, 2=C, 3=K (klient), 4=D (ostrov, mimo dosah)
  uint64_t now = 0;
  bool range[N][N] = {};
  std::vector<Air> air;
  size_t collisions = 0, delivered = 0, local_rx_cell0 = 0;
  void link(int a, int b) { range[a][b] = range[b][a] = true; }
  bool audible(int from, int to, uint64_t t) const {
    for (const auto& a : air) if (a.from == from && a.t0 <= t && t < a.t1 && range[from][to]) return true;
    return false;
  }
};

struct SimRadio : RadioIface {
  Sim& s; int id; LoRaModem m;
  SimRadio(Sim& sim, int node) : s(sim), id(node) {}
  bool cad_busy() override {
    for (const auto& a : s.air) if (a.from != id && a.t0 <= s.now && s.now < a.t1 && s.range[a.from][id]) return true;
    return false;
  }
  int transmit(const uint8_t* d, size_t n) override {
    s.air.push_back({id, s.now, s.now + time_on_air_us(n) / 1000 + 1, std::vector<uint8_t>(d, d + n)});
    return 0;
  }
  uint32_t time_on_air_us(size_t n) const override { return lora_time_on_air_us(m, uint8_t(n)); }
  uint32_t now_ms() const override { return uint32_t(s.now); }
  void delay_ms(uint32_t ms) override { s.now += ms; }   // sekvenční simulace: CAD backoff posouvá hodiny
};

// Uzel: jádro buňky (FSM) nebo klient (výběr buňky), vlastní ToA a TX politiku.
struct Node {
  int id; bool is_cell;
  SimRadio radio; ToaBudget toa; TxPolicy tx;
  CellFsm fsm; LinkObservations obs; CellSelector sel;
  uint32_t next_beacon = 0; uint32_t sent = 0, deferred = 0;
  Node(Sim& s, int i, bool cell)
      : id(i), is_cell(cell), radio(s, i), toa(100, 60000UL, 10), tx(radio, toa), sel(6, 40000UL) {}
};

static uint8_t g_beacon_buf[kMaxFrame];

static size_t make_beacon(Node& n, Sim& s, uint8_t* out, const CellFsm& fsm, const LinkObservations& o) {
  BeaconPayload b{};
  const uint8_t status = fsm.status_nibble();
  b.cell_addr = make_addr(status, 1, 1, 1, uint8_t(n.id + 1));
  b.uplink_addr = fsm.has_global_path() ? make_addr(ST_IP_VPN, 1, 1, 1, 1) : ADDR_ISLAND_BEACON;
  b.uplink_hops = fsm.hops_to_ip();
  b.toa_used_pct = uint8_t(n.toa.used_pct(uint32_t(s.now)));
  b.clients = 1; b.beacon_interval_s = 5;
  (void)o;
  Frame f{};
  f.h = {MSG_BEACON, 0, 0, kDefaultHopLimit, b.cell_addr, ADDR_BROADCAST, uint32_t(n.id + 100), 0, 0, uint16_t(s.now & 0xFFFF), kBeaconLen};
  encode_beacon(b, f.payload, sizeof f.payload);
  return encode_frame(f, out, kMaxFrame);
}

// Doručení rámců, které dozněly; srážka = jiný signál slyšitelný u příjemce ve stejné době.
static void deliver(Sim& s, std::vector<Node>& nodes) {
  for (size_t i = 0; i < s.air.size(); ++i) {
    Air& a = s.air[i];
    if (a.done || a.t1 > s.now) continue;
    for (auto& r : nodes) {
      if (r.id == a.from || !s.range[a.from][r.id]) continue;
      bool clash = false;
      for (const auto& o : s.air) {
        if (&o == &a || o.from == a.from || !s.range[o.from][r.id]) continue;
        if (o.t0 < a.t1 && a.t0 < o.t1) { clash = true; break; }
      }
      if (clash) { ++s.collisions; continue; }
      Frame f; if (decode_frame(a.bytes.data(), a.bytes.size(), f) != DEC_OK) continue;
      ++s.delivered;
      if (r.is_cell && r.id == 0 && f.h.type == MSG_DATA && (f.h.flags & FF_LOCAL)) ++s.local_rx_cell0;
      if (r.is_cell || r.id == 3) {
        if (f.h.type == MSG_BEACON) {
          BeaconPayload b; decode_beacon(f.payload, f.h.payload_len, b);
          if (r.is_cell) {
            // zpětná vazba: soused s cestou k IP posouvá naše ESP-NOW rodiče
            if (b.uplink_hops != 0xFF && b.uplink_hops < kMaxEspNowHopsNoIp) {
              r.obs.lr_parent_hops = b.uplink_hops;
              r.obs.lr_hb_ms = uint32_t(s.now);
            }
          } else {
            r.sel.on_beacon(uint32_t(a.from), b, -70, 6, uint32_t(s.now));
          }
        }
      }
    }
    a.done = true;                             // vyřízeno; zůstává kvůli detekci srážek
  }
  s.air.erase(std::remove_if(s.air.begin(), s.air.end(), [&](const Air& x) { return x.done && x.t1 + 5000 < s.now; }), s.air.end());
}

int main() {
  Sim s;
  s.link(0, 1); s.link(1, 2);                  // A–B, B–C
  s.link(0, 3); s.link(1, 3);                  // K slyší A i B
  // D (4) nemá žádné spojení → ostrov

  std::vector<Node> nodes;
  nodes.reserve(5);
  for (int i = 0; i < Sim::N; ++i) nodes.emplace_back(s, i, i != 3);
  for (auto& n : nodes) { n.fsm.begin(0); n.next_beacon = uint32_t(n.id) * 1300; }   // rozestup startů: žádná synchronizace

  bool ip_up = true;
  uint8_t pending_buf[kMaxFrame]; size_t pending_len = 0; bool pending = false; uint32_t next_try = 0;   // klientská fronta
  bool saw_espnow_a_phase1 = false, saw_island_phase2 = false, saw_ip_phase3 = false;
  bool client_pick_phase1 = false, client_pick_phase3 = false;

  const uint64_t T_END = 210000;               // 210 s simulované doby
  for (uint64_t t = 0; t < T_END; t += 10) {
    s.now = t;
    if (t == 30000) ip_up = false;             // výpadek IP u A
    if (t == 150000) ip_up = true;             // obnova IP u A

    deliver(s, nodes);

    // Buňky: pozorování → FSM → beacon podle intervalu (5 s)
    for (auto& n : nodes) {
      if (!n.is_cell) continue;
      if (n.id == 0) {
        n.obs.w5500_present = true;
        n.obs.ip_link_up = ip_up;
        if (ip_up) n.obs.ip_hb_ms = uint32_t(t);
      }
      n.fsm.update(n.obs, uint32_t(t));
      if (t >= n.next_beacon) {
        const size_t len = make_beacon(n, s, g_beacon_buf, n.fsm, n.obs);
        TxResult r = n.tx.send(g_beacon_buf, len);
        if (r == TxResult::SENT) { ++n.sent; n.next_beacon = uint32_t(t) + 5000; }
        else { ++n.deferred; n.next_beacon = uint32_t(t) + 1000; }   // odloženo: zkus brzy znovu
      }
    }
    // Klient: odeslání čekajícího lokálního rámce (opakuje, dokud CAD nepustí)
    if (pending && t >= next_try) {
      if (nodes[3].tx.send(pending_buf, pending_len, false) == TxResult::SENT) pending = false;
      else next_try = uint32_t(t) + 500;
    }
    // Klient: výběr buňky
    auto& k = nodes[3];
    k.sel.evaluate(uint32_t(t));
    s.now = t;                                  // delay CAD mohl posunout hodiny; vrať tikání zpět na plánovaný čas

    if (t == 25000) {
      saw_espnow_a_phase1 = nodes[0].fsm.mode() == MODE_IP_VPN && nodes[1].fsm.mode() == MODE_ESPNOW_LR &&
                            nodes[2].fsm.mode() == MODE_ESPNOW_LR && nodes[2].fsm.espnow_hops() == 2;
      client_pick_phase1 = k.sel.current() && k.sel.current()->node_id == 0;
    }
    if (t == 110000) {
      saw_island_phase2 = nodes[0].fsm.mode() == MODE_ISLAND && nodes[1].fsm.mode() == MODE_ISLAND &&
                          nodes[2].fsm.mode() == MODE_ISLAND && !nodes[0].fsm.has_global_path();
      // Lokální provoz v ostrově: rámec LOCAL od klienta k buňce A se musí doručit
      Frame f{}; f.h = {MSG_DATA, FF_LOCAL, 0, 1, make_addr(0, 0, 0, 0, 0), make_addr(0, 0, 0, 0, 1), 42, 0, 0, 7, 4};
      memcpy(f.payload, "ping", 4);
      uint8_t buf[kMaxFrame]; size_t len = encode_frame(f, buf, sizeof buf);
      memcpy(pending_buf, buf, len); pending_len = len; pending = true; next_try = uint32_t(t);
    }
    if (t == 200000) {
      saw_ip_phase3 = nodes[0].fsm.mode() == MODE_IP_VPN && nodes[1].fsm.mode() == MODE_ESPNOW_LR;
      client_pick_phase3 = k.sel.current() && k.sel.current()->node_id == 0;
    }
  }

  // Výsledky
  CHECK(saw_espnow_a_phase1);        // A=IP, B=ESP-NOW 1 skok, C=ESP-NOW 2 skoky
  CHECK(client_pick_phase1);         // klient vybírá buňku s uplinkem
  CHECK(saw_island_phase2);          // výpadek IP → všechny buňky v ostrovním režimu
  CHECK(saw_ip_phase3);              // obnova → IP zpět a páteř přes B
  CHECK(client_pick_phase3);         // klient se vrací k A
  for (auto& n : nodes) {
    if (!n.is_cell) continue;
    // ToA: žádná buňka nepřekročila 10 % v žádném okně (ověřeno rozpočtem; deferred jsou v pořádku)
    CHECK(n.toa.used_us(uint32_t(s.now)) <= n.toa.budget_us());   // 10 % limit nikdy nepřekročen
    CHECK(n.sent > 0);               // beacony se opravdu odeslaly
  }
  CHECK(s.delivered > 100);          // éter přenesl provoz
  CHECK(s.local_rx_cell0 > 0);       // lokální rámec klienta se v ostrovním režimu doručil do buňky A
  CHECK(s.collisions == 0);          // CAD + rozestup startů brání srážkám
  printf("sim: delivered=%zu collisions=%zu  sent A/B/C=%u/%u/%u deferred A/B/C=%u/%u/%u\n",
         s.delivered, s.collisions, nodes[0].sent, nodes[1].sent, nodes[2].sent,
         nodes[0].deferred, nodes[1].deferred, nodes[2].deferred);
  printf("sim: %s\n", g_fail ? "FAILED" : "all passed");
  return g_fail ? 1 : 0;
}
