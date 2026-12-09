// SPDX-License-Identifier: GPL-3.0-or-later
// Hlídač Time-on-Air: klouzavé okno, výchozí 10 % (ETSI EN 300 220, sub-pásmo 869.4–869.65 MHz).
#pragma once
#include <stdint.h>

namespace sn {

struct LoRaModem {
  uint8_t  sf = 9;            // 7..12
  uint32_t bw_hz = 125000;
  uint8_t  cr = 1;            // 1..4 → 4/5..4/8
  uint16_t preamble = 8;
  bool     crc = true;
  bool     implicit_header = false;
  bool     low_dr_optimize() const { return (sf >= 11 && bw_hz <= 125000) || (sf == 12 && bw_hz <= 250000); }
};

// Doba vysílání v mikrosekundách podle Semtech AN1200.13.
uint32_t lora_time_on_air_us(const LoRaModem& m, uint8_t payload_len);

class ToaBudget {
 public:
  static constexpr int kBuckets = 60;
  // duty_permille: 100 = 10 %; window_ms: délka klouzavého okna; priority_reserve_pct:
  // podíl rozpočtu vyhrazený jen pro FF_PRIORITY rámce (nouzová pravidla).
  explicit ToaBudget(uint16_t duty_permille = 100, uint32_t window_ms = 3600000UL, uint8_t priority_reserve_pct = 10);

  uint32_t budget_us() const { return budget_us_; }
  uint32_t used_us(uint32_t now_ms);
  uint8_t  used_pct(uint32_t now_ms);                       // 0..100 z celého rozpočtu
  bool     can_transmit(uint32_t toa_us, uint32_t now_ms, bool priority = false);
  void     commit(uint32_t toa_us, uint32_t now_ms);
  // Kolik ms počkat, než se uvolní rozpočet pro toa_us (0 = hned; 0xFFFFFFFF = nikdy).
  uint32_t wait_hint_ms(uint32_t toa_us, uint32_t now_ms, bool priority = false);

 private:
  void advance(uint32_t now_ms);
  uint32_t limit_us(bool priority) const;
  uint32_t window_ms_, bucket_ms_, budget_us_;
  uint8_t reserve_pct_;
  uint32_t buckets_[kBuckets] = {0};
  uint32_t head_epoch_ = 0;   // index aktuálního bucketu (absolutní)
  bool started_ = false;
};

}  // namespace sn
