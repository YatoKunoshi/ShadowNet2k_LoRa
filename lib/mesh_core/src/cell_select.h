// SPDX-License-Identifier: GPL-3.0-or-later
// Výběr obsluhující buňky klientem na základě MSG_BEACON (s hysterezí).
#pragma once
#include <stdint.h>
#include "proto_codec.h"

namespace sn {

struct CellCandidate {
  BeaconPayload beacon;
  uint32_t node_id;
  int16_t rssi; int8_t snr;
  uint32_t last_seen_ms;
  bool valid;
};

class CellSelector {
 public:
  static constexpr int kMax = 8;
  CellSelector(int16_t hysteresis_db = 6, uint32_t lost_ms = 180000UL) : hyst_(hysteresis_db), lost_ms_(lost_ms) {}
  void on_beacon(uint32_t node_id, const BeaconPayload& b, int16_t rssi, int8_t snr, uint32_t now_ms);
  // Vyhodnotí a případně přepne; vrací true při změně obsluhující buňky.
  bool evaluate(uint32_t now_ms);
  const CellCandidate* current() const { return cur_ >= 0 ? &c_[cur_] : nullptr; }
  static int score(const CellCandidate& c);   // vyšší = lepší

 private:
  CellCandidate c_[kMax] = {};
  int cur_ = -1;
  int16_t hyst_;
  uint32_t lost_ms_;
};

}  // namespace sn
