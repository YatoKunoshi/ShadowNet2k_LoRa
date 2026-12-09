// SPDX-License-Identifier: GPL-3.0-or-later
// cell_fsm: automatická volba režimu buňky s hysterezí a heartbeat dohledem.
//   priorita: IP/VPN > ESP-NOW LR (≤4 skoky) > 868 MHz LoRa repeater > ostrov
#pragma once
#include <stdint.h>
#include "proto_codec.h"

namespace sn {

enum CellMode : uint8_t { MODE_BOOT = 0, MODE_IP_VPN, MODE_ESPNOW_LR, MODE_LORA_REPEATER, MODE_ISLAND };
const char* mode_name(CellMode m);

struct FsmConfig {
  uint32_t ip_hb_timeout_ms   = 15000;   // bez heartbeatu páteře → IP nedostupné
  uint32_t lr_hb_timeout_ms   = 10000;   // bez heartbeatu ESP-NOW rodiče
  uint32_t lora_beacon_timeout_ms = 180000; // 3× beacon interval sousední buňky
  uint32_t hold_up_ms         = 10000;   // lepší režim musí být stabilní tak dlouho (anti-flap)
  uint32_t hold_down_ms       = 3000;    // tolerance krátkého výpadku aktuálního režimu
  uint32_t min_dwell_ms       = 5000;    // min. doba v režimu mezi přepnutími
  uint32_t boot_grace_ms      = 8000;    // po startu poslouchat (RX-first), teprve pak rozhodnout
};

// Pozorování dodávaná z ovladačů (časová razítka v ms, 0 = nikdy).
struct LinkObservations {
  bool     w5500_present = false;   // SPI sonda (VERSIONR == 0x04)
  bool     ip_link_up    = false;   // PHY link + IP adresa
  uint32_t ip_hb_ms      = 0;       // poslední úspěšný heartbeat IP/VPN páteře
  uint8_t  lr_parent_hops = 0xFF;   // hops_to_ip nejlepšího ESP-NOW rodiče (0 = IP brána)
  uint32_t lr_hb_ms      = 0;       // poslední heartbeat od tohoto rodiče
  uint32_t lora_uplink_beacon_ms = 0; // poslední beacon sousední buňky s uplinkem na 868 MHz
};

class CellFsm {
 public:
  explicit CellFsm(const FsmConfig& cfg = FsmConfig()) : cfg_(cfg) {}
  void begin(uint32_t now_ms) { boot_ms_ = now_ms; mode_ = MODE_BOOT; entered_ms_ = now_ms; }
  // Vyhodnoť; vrací true, pokud se režim změnil.
  bool update(const LinkObservations& o, uint32_t now_ms);

  CellMode mode() const { return mode_; }
  uint8_t  espnow_hops() const { return lr_hops_; }       // naše vzdálenost k IP (1..4)
  uint8_t  hops_to_ip() const;                             // pro beacon / heartbeat
  uint8_t  status_nibble() const;                          // R_hi pro 0xRRXXXXXX
  bool     has_global_path() const { return mode_ == MODE_IP_VPN || mode_ == MODE_ESPNOW_LR || mode_ == MODE_LORA_REPEATER; }
  uint32_t transitions() const { return transitions_; }
  bool     available(CellMode m, const LinkObservations& o, uint32_t now_ms) const;

 private:
  CellMode best_available(const LinkObservations& o, uint32_t now_ms) const;
  void enter(CellMode m, const LinkObservations& o, uint32_t now_ms);
  FsmConfig cfg_;
  CellMode mode_ = MODE_BOOT;
  uint8_t lr_hops_ = 0;
  uint32_t boot_ms_ = 0, entered_ms_ = 0;
  CellMode candidate_ = MODE_BOOT; uint32_t candidate_since_ = 0;
  uint32_t lost_since_ = 0; bool lost_ = false;
  uint32_t transitions_ = 0;
};

}  // namespace sn
