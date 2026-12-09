// SPDX-License-Identifier: GPL-3.0-or-later
// Autodetekce W5500 přes SPI: čtení VERSIONR (adresa 0x0039, očekávaná hodnota 0x04).
#pragma once
#include "../common/board_pins.h"
#include "hal_spi_bus.h"

namespace sn {

inline bool w5500_probe(SpiBus& bus) {
  // Control byte: BSB=0 (common), RWB=0 (read), OM=00 (VDM) → 0x00
  uint8_t v;
  {
    SpiBus::Lock l(bus, PIN_ETH_NSS);
    l.xfer(0x00); l.xfer(0x39); l.xfer(0x00);
    v = l.xfer(0x00);
  }
  return v == 0x04;
}

inline void w5500_hw_reset() {
  pinMode(PIN_ETH_RST, OUTPUT);
  digitalWrite(PIN_ETH_RST, LOW); delay(2);
  digitalWrite(PIN_ETH_RST, HIGH); delay(150);
}

}  // namespace sn
