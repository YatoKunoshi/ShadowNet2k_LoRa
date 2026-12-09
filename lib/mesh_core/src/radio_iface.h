// SPDX-License-Identifier: GPL-3.0-or-later
// Abstrakce rádia pro 868 MHz (SX1262). Implementace: ovladač na ESP32 (RadioLib),
// v testech mock. Politika vysílání (tx_policy.h) pracuje jen přes toto rozhraní.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace sn {

enum class TxResult : uint8_t {
  SENT = 0,
  DEFERRED_BUSY,      // CAD/LBT: kanál obsazen
  DEFERRED_TOA,       // 10% ToA rozpočet vyčerpán
  DEFERRED_NO_LBT,    // ovladač nevrátil výsledek CAD (chyba)
  HW_ERROR,
};

class RadioIface {
 public:
  virtual ~RadioIface() = default;
  // Channel Activity Detection: true = kanál je obsazen.
  virtual bool cad_busy() = 0;
  // Odešle rámec; vrací HW chybu nebo 0. Doba vysílání je výsledkem time_on_air_us.
  virtual int transmit(const uint8_t* data, size_t len) = 0;
  virtual uint32_t time_on_air_us(size_t len) const = 0;
  virtual uint32_t now_ms() const = 0;
  virtual void delay_ms(uint32_t ms) = 0;
};

}  // namespace sn
