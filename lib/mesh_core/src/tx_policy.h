// SPDX-License-Identifier: GPL-3.0-or-later
// Politika vysílání na 868 MHz: CAD/LBT → 10% ToA rozpočet → TX. Nikdy nevysílat naslepo.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "radio_iface.h"
#include "toa_budget.h"

namespace sn {

struct TxPolicyConfig {
  uint8_t  cad_retries = 3;     // kolikrát zkusit CAD před odkladem
  uint32_t cad_backoff_ms = 50; // čekání mezi pokusy CAD (náhodnost doplní volající)
};

class TxPolicy {
 public:
  TxPolicy(RadioIface& radio, ToaBudget& budget, TxPolicyConfig cfg = TxPolicyConfig())
      : radio_(radio), budget_(budget), cfg_(cfg) {}

  // Pokus o odeslání. Při DEFERRED_* se rámec NEodeslal; volající ho smí zařadit do fronty.
  TxResult send(const uint8_t* data, size_t len, bool priority = false);

  uint32_t sent_count() const { return sent_; }
  uint32_t deferred_count() const { return deferred_; }

 private:
  RadioIface& radio_;
  ToaBudget& budget_;
  TxPolicyConfig cfg_;
  uint32_t sent_ = 0, deferred_ = 0;
};

}  // namespace sn
