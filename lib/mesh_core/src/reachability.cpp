// SPDX-License-Identifier: GPL-3.0-or-later
#include "reachability.h"

namespace sn {

Neighbor* ReachabilityTable::upsert(uint32_t node_id, const uint8_t* mac, addr_t addr, Iface iface,
                                    int16_t rssi, int8_t snr, uint8_t hops, uint32_t now) {
  Neighbor* slot = nullptr;
  Neighbor* oldest = &n_[0];
  for (auto& n : n_) {
    if (n.valid && n.node_id == node_id && n.iface == iface) { slot = &n; break; }
    if (!n.valid && !slot) slot = &n;
    if (n.valid && oldest->valid && (now - n.last_seen_ms) > (now - oldest->last_seen_ms)) oldest = &n;
  }
  if (!slot) slot = oldest;  // tabulka plná → přepiš nejstarší
  slot->node_id = node_id;
  if (mac) memcpy(slot->mac, mac, 6); else memset(slot->mac, 0, 6);
  slot->addr = addr; slot->iface = iface; slot->rssi = rssi; slot->snr = snr;
  slot->hops_to_ip = hops; slot->last_seen_ms = now; slot->valid = true;
  return slot;
}

void ReachabilityTable::expire(uint32_t now) {
  for (auto& n : n_) if (n.valid && (now - n.last_seen_ms) > ttl_ms_) n.valid = false;
  for (auto& r : r_) if (r.valid && (now - r.t_ms) > ttl_ms_) r.valid = false;
}

void ReachabilityTable::learn_route(addr_t addr, uint32_t via, Iface iface, uint32_t now) {
  const uint32_t key = route_key(addr);
  RouteEntry* slot = nullptr; RouteEntry* oldest = &r_[0];
  for (auto& r : r_) {
    if (r.valid && r.key == key) { slot = &r; break; }
    if (!r.valid && !slot) slot = &r;
    if (r.valid && oldest->valid && (now - r.t_ms) > (now - oldest->t_ms)) oldest = &r;
  }
  if (!slot) slot = oldest;
  *slot = {key, via, iface, now, true};
}

const Neighbor* ReachabilityTable::neighbor_by(uint32_t id, Iface iface) const {
  for (auto& n : n_) if (n.valid && n.node_id == id && n.iface == iface) return &n;
  return nullptr;
}

const Neighbor* ReachabilityTable::find_node(uint32_t id) const {
  for (auto& n : n_) if (n.valid && n.node_id == id) return &n;
  return nullptr;
}

const Neighbor* ReachabilityTable::best_uplink(Iface iface, uint8_t max_hops, uint32_t now) const {
  const Neighbor* best = nullptr;
  for (auto& n : n_) {
    if (!n.valid || n.iface != iface || (now - n.last_seen_ms) > ttl_ms_) continue;
    if (n.hops_to_ip == 0xFF || n.hops_to_ip > max_hops) continue;
    if (!status_has_uplink(get_status(n.addr))) continue;
    if (!best || n.hops_to_ip < best->hops_to_ip ||
        (n.hops_to_ip == best->hops_to_ip && n.rssi > best->rssi)) best = &n;
  }
  return best;
}

RouteDecision ReachabilityTable::route(addr_t dst, addr_t me, bool have_uplink) const {
  if (is_broadcast(dst) || is_local_site(dst) || route_key(dst) == route_key(me)) return {RT_LOCAL, nullptr};
  if (is_special(dst)) return {RT_DROP, nullptr};
  for (auto& r : r_)                                   // naučená přesná cesta má přednost
    if (r.valid && r.key == route_key(dst))
      if (const Neighbor* n = neighbor_by(r.via_node, r.iface)) return {RT_NEIGHBOR, n};
  const uint8_t my_match = hierarchy_match(dst, me);
  const Neighbor* best = nullptr;
  uint8_t best_match = my_match;
  for (auto& n : n_) {
    if (!n.valid) continue;
    uint8_t m = hierarchy_match(dst, n.addr);
    if (m == 4) return {RT_NEIGHBOR, &n};              // přímý soused je cílem
    if (m > best_match || (best && m == best_match && n.rssi > best->rssi && m > my_match)) {
      best = &n; best_match = m;
    }
  }
  if (best) return {RT_NEIGHBOR, best};               // soused je v hierarchii blíž cíli
  if (have_uplink) return {RT_UPLINK, nullptr};
  return {RT_DROP, nullptr};                           // ostrov: neodesílat globálně do éteru
}

int ReachabilityTable::count() const { int c = 0; for (auto& n : n_) c += n.valid; return c; }

}  // namespace sn
