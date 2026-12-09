// SPDX-License-Identifier: GPL-3.0-or-later
#include "toa_budget.h"

namespace sn {

uint32_t lora_time_on_air_us(const LoRaModem& m, uint8_t pl) {
  // časy v ns*1000 aby se předešlo float; Tsym[us] = 2^SF * 1e6 / BW
  const uint64_t tsym_ns = (uint64_t(1) << m.sf) * 1000000000ULL / m.bw_hz;
  const int de = m.low_dr_optimize() ? 1 : 0;
  const int ih = m.implicit_header ? 1 : 0;
  int num = 8 * pl - 4 * m.sf + 28 + 16 * (m.crc ? 1 : 0) - 20 * ih;
  int den = 4 * (m.sf - 2 * de);
  int ceil_v = num > 0 ? (num + den - 1) / den : 0;
  uint64_t n_payload = 8 + uint64_t(ceil_v) * (m.cr + 4);
  // preamble: (npre + 4.25) symbolů
  uint64_t t_pre_ns = (uint64_t(m.preamble) * 4 + 17) * tsym_ns / 4;
  return uint32_t((t_pre_ns + n_payload * tsym_ns) / 1000);
}

ToaBudget::ToaBudget(uint16_t duty_permille, uint32_t window_ms, uint8_t reserve_pct)
    : window_ms_(window_ms), bucket_ms_(window_ms / kBuckets ? window_ms / kBuckets : 1),
      budget_us_(uint32_t(uint64_t(window_ms) * 1000ULL * duty_permille / 1000ULL)),
      reserve_pct_(reserve_pct > 100 ? 100 : reserve_pct) {}

void ToaBudget::advance(uint32_t now_ms) {
  const uint32_t epoch = now_ms / bucket_ms_;
  if (!started_) { head_epoch_ = epoch; started_ = true; return; }
  if (epoch == head_epoch_) return;
  uint32_t steps = epoch - head_epoch_;
  if (steps > kBuckets) steps = kBuckets;
  for (uint32_t i = 1; i <= steps; ++i) buckets_[(head_epoch_ + i) % kBuckets] = 0;
  head_epoch_ = epoch;
}

uint32_t ToaBudget::used_us(uint32_t now_ms) {
  advance(now_ms);
  uint64_t s = 0;
  for (uint32_t b : buckets_) s += b;
  return s > 0xFFFFFFFFULL ? 0xFFFFFFFFu : uint32_t(s);
}

uint8_t ToaBudget::used_pct(uint32_t now_ms) {
  uint64_t p = uint64_t(used_us(now_ms)) * 100 / (budget_us_ ? budget_us_ : 1);
  return p > 100 ? 100 : uint8_t(p);
}

uint32_t ToaBudget::limit_us(bool priority) const {
  return priority ? budget_us_ : uint32_t(uint64_t(budget_us_) * (100 - reserve_pct_) / 100);
}

bool ToaBudget::can_transmit(uint32_t toa_us, uint32_t now_ms, bool priority) {
  return uint64_t(used_us(now_ms)) + toa_us <= limit_us(priority);
}

void ToaBudget::commit(uint32_t toa_us, uint32_t now_ms) {
  advance(now_ms);
  buckets_[head_epoch_ % kBuckets] += toa_us;
}

uint32_t ToaBudget::wait_hint_ms(uint32_t toa_us, uint32_t now_ms, bool priority) {
  if (toa_us > limit_us(priority)) return 0xFFFFFFFFu;
  uint64_t used = used_us(now_ms);
  if (used + toa_us <= limit_us(priority)) return 0;
  // Nejstarší buckety vypadnou postupně: simulace.
  for (uint32_t k = 1; k <= kBuckets; ++k) {
    used -= buckets_[(head_epoch_ + k) % kBuckets];
    if (used + toa_us <= limit_us(priority)) return k * bucket_ms_ - (now_ms % bucket_ms_);
  }
  return window_ms_;
}

}  // namespace sn
