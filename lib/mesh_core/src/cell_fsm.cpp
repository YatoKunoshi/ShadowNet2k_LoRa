// SPDX-License-Identifier: GPL-3.0-or-later
#include "cell_fsm.h"
#include <initializer_list>

namespace sn {

const char* mode_name(CellMode m) {
  switch (m) {
    case MODE_BOOT: return "BOOT";
    case MODE_IP_VPN: return "IP_VPN";
    case MODE_ESPNOW_LR: return "ESPNOW_LR";
    case MODE_LORA_REPEATER: return "LORA_REPEATER";
    case MODE_ISLAND: return "ISLAND";
  }
  return "?";
}

static inline bool fresh(uint32_t ts, uint32_t now, uint32_t timeout) {
  return ts != 0 && (now - ts) <= timeout;
}

bool CellFsm::available(CellMode m, const LinkObservations& o, uint32_t now) const {
  switch (m) {
    case MODE_IP_VPN:
      return o.w5500_present && o.ip_link_up && fresh(o.ip_hb_ms, now, cfg_.ip_hb_timeout_ms);
    case MODE_ESPNOW_LR:
      // rodič má ≤3 skoky → my budeme mít ≤4 (strop páteře bez IP)
      return o.lr_parent_hops < kMaxEspNowHopsNoIp && fresh(o.lr_hb_ms, now, cfg_.lr_hb_timeout_ms);
    case MODE_LORA_REPEATER:
      return fresh(o.lora_uplink_beacon_ms, now, cfg_.lora_beacon_timeout_ms);
    case MODE_ISLAND:
      return true;
    default:
      return false;
  }
}

CellMode CellFsm::best_available(const LinkObservations& o, uint32_t now) const {
  for (CellMode m : {MODE_IP_VPN, MODE_ESPNOW_LR, MODE_LORA_REPEATER})
    if (available(m, o, now)) return m;
  return MODE_ISLAND;
}

void CellFsm::enter(CellMode m, const LinkObservations& o, uint32_t now) {
  if (m == MODE_ESPNOW_LR) lr_hops_ = uint8_t(o.lr_parent_hops + 1);
  if (m == mode_) return;
  mode_ = m; entered_ms_ = now; lost_ = false; candidate_ = m; candidate_since_ = now;
  ++transitions_;
}

bool CellFsm::update(const LinkObservations& o, uint32_t now) {
  const CellMode before = mode_;
  if (mode_ == MODE_BOOT) {
    // RX-first: během boot_grace jen posloucháme; IP rozhodne okamžitě, je-li ověřené
    if (available(MODE_IP_VPN, o, now) || (now - boot_ms_) >= cfg_.boot_grace_ms)
      enter(best_available(o, now), o, now);
    return mode_ != before;
  }

  const CellMode best = best_available(o, now);
  const bool cur_ok = available(mode_, o, now);

  // 1) Degradace: aktuální režim ztratil spojení (heartbeat timeout) → po hold_down přepnout dolů
  if (!cur_ok) {
    if (!lost_) { lost_ = true; lost_since_ = now; }
    if ((now - lost_since_) >= cfg_.hold_down_ms) enter(best, o, now);
    return mode_ != before;
  }
  lost_ = false;
  if (mode_ == MODE_ESPNOW_LR && o.lr_parent_hops < kMaxEspNowHopsNoIp) lr_hops_ = uint8_t(o.lr_parent_hops + 1);

  // 2) Povýšení: lepší režim musí být stabilně dostupný hold_up_ms a musíme být v režimu min_dwell
  if (best < mode_) {
    if (candidate_ != best) { candidate_ = best; candidate_since_ = now; }
    if ((now - candidate_since_) >= cfg_.hold_up_ms && (now - entered_ms_) >= cfg_.min_dwell_ms)
      enter(best, o, now);
  } else {
    candidate_ = mode_; candidate_since_ = now;
  }
  return mode_ != before;
}

uint8_t CellFsm::hops_to_ip() const {
  switch (mode_) {
    case MODE_IP_VPN: return 0;
    case MODE_ESPNOW_LR: return lr_hops_;
    default: return 0xFF;   // přes LoRa repeater nenabízíme ESP-NOW páteř dalším buňkám
  }
}

uint8_t CellFsm::status_nibble() const {
  switch (mode_) {
    case MODE_IP_VPN: return ST_IP_VPN;
    case MODE_ESPNOW_LR: return espnow_status_for_hops(lr_hops_);
    case MODE_LORA_REPEATER: return ST_LORA_REPEATER;
    case MODE_ISLAND: return ST_ISLAND;
    default: return ST_UNKNOWN;
  }
}

}  // namespace sn
