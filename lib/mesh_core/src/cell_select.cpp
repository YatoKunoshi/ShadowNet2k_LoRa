// SPDX-License-Identifier: GPL-3.0-or-later
#include "cell_select.h"

namespace sn {

int CellSelector::score(const CellCandidate& c) {
  int s = c.rssi + (c.snr < 0 ? c.snr : 0);                // dBm + penalizace záporného SNR
  if (!beacon_is_island(c.beacon)) s += 20;                // buňka s cestou do sítě má přednost
  if (c.beacon.uplink_hops != 0xFF) s += 4 - (c.beacon.uplink_hops > 4 ? 4 : c.beacon.uplink_hops);
  s -= c.beacon.toa_used_pct / 10;                         // vytížená buňka (ToA) je méně vhodná
  return s;
}

void CellSelector::on_beacon(uint32_t id, const BeaconPayload& b, int16_t rssi, int8_t snr, uint32_t now) {
  int slot = -1, oldest = 0;
  for (int i = 0; i < kMax; ++i) {
    if (c_[i].valid && c_[i].node_id == id) { slot = i; break; }
    if (!c_[i].valid && slot < 0) slot = i;
    if (c_[i].valid && (now - c_[i].last_seen_ms) > (now - c_[oldest].last_seen_ms)) oldest = i;
  }
  if (slot < 0) { slot = (oldest == cur_) ? (oldest + 1) % kMax : oldest; }
  c_[slot] = {b, id, rssi, snr, now, true};
}

bool CellSelector::evaluate(uint32_t now) {
  for (int i = 0; i < kMax; ++i)
    if (c_[i].valid && (now - c_[i].last_seen_ms) > lost_ms_) { c_[i].valid = false; if (i == cur_) cur_ = -1; }
  int best = -1;
  for (int i = 0; i < kMax; ++i)
    if (c_[i].valid && (best < 0 || score(c_[i]) > score(c_[best]))) best = i;
  if (best < 0 || best == cur_) return false;
  if (cur_ >= 0 && score(c_[best]) < score(c_[cur_]) + hyst_) return false;
  cur_ = best;
  return true;
}

}  // namespace sn
