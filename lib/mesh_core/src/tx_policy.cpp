// SPDX-License-Identifier: GPL-3.0-or-later
#include "tx_policy.h"

namespace sn {

TxResult TxPolicy::send(const uint8_t* data, size_t len, bool priority) {
  // 1) ToA: kontrola ještě před CAD, ať se neposlouchá zbytečně
  const uint32_t toa = radio_.time_on_air_us(len);
  const uint32_t now = radio_.now_ms();
  if (!budget_.can_transmit(toa, now, priority)) {
    ++deferred_;
    return TxResult::DEFERRED_TOA;
  }
  // 2) LBT / CAD: poslech před vysíláním, opakovaně
  bool clear = false;
  for (uint8_t i = 0; i <= cfg_.cad_retries; ++i) {
    if (!radio_.cad_busy()) { clear = true; break; }
    if (i < cfg_.cad_retries) radio_.delay_ms(cfg_.cad_backoff_ms);
  }
  if (!clear) {
    ++deferred_;
    return TxResult::DEFERRED_BUSY;
  }
  // 3) TX; ToA se účtuje až po úspěšném odeslání
  if (radio_.transmit(data, len) != 0) return TxResult::HW_ERROR;
  budget_.commit(toa, radio_.now_ms());
  ++sent_;
  return TxResult::SENT;
}

}  // namespace sn
