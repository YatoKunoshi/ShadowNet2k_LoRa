// SPDX-License-Identifier: GPL-3.0-or-later
// router_and_reachability: tabulka dosažitelnosti (mac → site_id, RSSI/SNR, TTL)
// a hierarchické směrování podle geoID / sektor / podsektor / buňka.
#pragma once
#include <stdint.h>
#include <string.h>
#include "proto_codec.h"

namespace sn {

enum Iface : uint8_t { IF_NONE = 0, IF_LORA = 1, IF_ESPNOW = 2, IF_IP = 3 };

struct Neighbor {
  uint8_t  mac[6];       // MAC (ESP-NOW) nebo 0 + node_id (LoRa)
  uint32_t node_id;
  addr_t   addr;         // 0xRRXXXXXX hlášená sousedem
  Iface    iface;
  int16_t  rssi;
  int8_t   snr;
  uint8_t  hops_to_ip;   // 0xFF = bez cesty
  uint32_t last_seen_ms;
  bool     valid;
};

enum RouteKind : uint8_t { RT_LOCAL, RT_NEIGHBOR, RT_UPLINK, RT_DROP };
struct RouteDecision { RouteKind kind; const Neighbor* via; };

class ReachabilityTable {
 public:
  static constexpr int kMax = 32;
  explicit ReachabilityTable(uint32_t ttl_ms = 120000UL) : ttl_ms_(ttl_ms) {}

  Neighbor* upsert(uint32_t node_id, const uint8_t* mac, addr_t addr, Iface iface,
                   int16_t rssi, int8_t snr, uint8_t hops_to_ip, uint32_t now_ms);
  void expire(uint32_t now_ms);
  const Neighbor* find_node(uint32_t node_id) const;
  // Nejlepší soused jako uplink na daném rozhraní: nejmenší hops_to_ip, pak RSSI.
  // max_hops_to_ip: soused smí mít nejvýš tolik skoků (ESP-NOW: 3 → my budeme 4).
  const Neighbor* best_uplink(Iface iface, uint8_t max_hops_to_ip, uint32_t now_ms) const;
  // Hierarchické směrování.
  RouteDecision route(addr_t dst, addr_t my_addr, bool have_uplink) const;
  // Zpětné učení (backward learning) z přeposlaných rámců / MSG_ROUTE_ADV:
  // cílová buňka `addr` je dosažitelná přes souseda `via_node`.
  void learn_route(addr_t addr, uint32_t via_node, Iface iface, uint32_t now_ms);
  int count() const;
  const Neighbor* at(int i) const { return n_[i].valid ? &n_[i] : nullptr; }

 private:
  struct RouteEntry { uint32_t key; uint32_t via_node; Iface iface; uint32_t t_ms; bool valid; };
  static constexpr int kRoutes = 64;
  const Neighbor* neighbor_by(uint32_t node_id, Iface iface) const;
  Neighbor n_[kMax] = {};
  RouteEntry r_[kRoutes] = {};
  uint32_t ttl_ms_;
};

}  // namespace sn
