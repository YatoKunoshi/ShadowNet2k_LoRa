// SPDX-License-Identifier: GPL-3.0-or-later
// Testy politiky vysílání (#2) přes mock rádio: CAD/LBT, ToA, chyby HW.
#include <stdio.h>
#include <string.h>
#include <vector>
#include "tx_policy.h"

using namespace sn;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

struct MockRadio : RadioIface {
  std::vector<bool> cad_script;   // true = obsazeno; po konci skriptu je kanál volný
  size_t cad_calls = 0;
  int tx_ret = 0;
  size_t tx_count = 0;
  uint32_t t = 1000;
  uint32_t toa_us = 100000;       // 100 ms na rámec
  bool cad_busy() override { ++cad_calls; bool b = cad_calls <= cad_script.size() ? cad_script[cad_calls - 1] : false; return b; }
  int transmit(const uint8_t*, size_t) override { ++tx_count; return tx_ret; }
  uint32_t time_on_air_us(size_t) const override { return toa_us; }
  uint32_t now_ms() const override { return t; }
  void delay_ms(uint32_t ms) override { t += ms; }
};

int main() {
  const uint8_t msg[4] = {1, 2, 3, 4};

  // Volný kanál → odesláno a ToA účtováno
  {
    MockRadio r; ToaBudget b(100, 60000, 10); TxPolicy p(r, b);
    CHECK(p.send(msg, 4) == TxResult::SENT);
    CHECK(r.tx_count == 1 && r.cad_calls == 1);
    CHECK(b.used_us(r.now_ms()) == 100000);
  }
  // Obsazený kanál po všechny pokusy → žádné TX (nikdy naslepo)
  {
    MockRadio r; r.cad_script = {true, true, true, true}; ToaBudget b(100, 60000, 10); TxPolicy p(r, b);
    CHECK(p.send(msg, 4) == TxResult::DEFERRED_BUSY);
    CHECK(r.tx_count == 0 && r.cad_calls == 4);
    CHECK(b.used_us(r.now_ms()) == 0);
    CHECK(p.deferred_count() == 1);
  }
  // Kanál se uvolní během opakování → odesláno
  {
    MockRadio r; r.cad_script = {true, true}; ToaBudget b(100, 60000, 10); TxPolicy p(r, b);
    CHECK(p.send(msg, 4) == TxResult::SENT);
    CHECK(r.tx_count == 1 && r.cad_calls == 3);
  }
  // Vyčerpaný ToA rozpočet → odklad BEZ CAD (šetří poslech i rozpočet)
  {
    MockRadio r; ToaBudget b(100, 60000, 10); TxPolicy p(r, b);
    r.toa_us = 5500000;               // 5.5 s > 90% z 6 s, nevejde se do limitu
    CHECK(p.send(msg, 4) == TxResult::DEFERRED_TOA);
    CHECK(r.cad_calls == 0 && r.tx_count == 0);
  }
  // Priorita smí využít rezervu 10 %
  {
    MockRadio r; ToaBudget b(100, 60000, 10); TxPolicy p(r, b);
    r.toa_us = 5800000;               // vejde se jen do plného rozpočtu 6 s
    CHECK(p.send(msg, 4, false) == TxResult::DEFERRED_TOA);
    CHECK(p.send(msg, 4, true) == TxResult::SENT);
  }
  // Chyba HW při TX → HW_ERROR, ToA se neúčtuje
  {
    MockRadio r; r.tx_ret = -1; ToaBudget b(100, 60000, 10); TxPolicy p(r, b);
    CHECK(p.send(msg, 4) == TxResult::HW_ERROR);
    CHECK(b.used_us(r.now_ms()) == 0);
  }
  // Dlouhý provoz: rozpočet se nikdy nepřekročí
  {
    MockRadio r; ToaBudget b(100, 3600000UL, 10); TxPolicy p(r, b);
    for (int i = 0; i < 20000; ++i) { p.send(msg, 4); r.t += 1000; }
    CHECK(b.used_us(r.now_ms()) <= b.budget_us());
    CHECK(p.sent_count() > 0 && p.deferred_count() > 0);
  }
  printf("tx_policy: %s\n", g_fail ? "FAILED" : "all passed");
  return g_fail ? 1 : 0;
}
