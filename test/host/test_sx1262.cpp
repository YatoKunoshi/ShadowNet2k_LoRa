// SPDX-License-Identifier: GPL-3.0-or-later
// Testy ovladače SX1262 přes mock HAL: sekvence příkazů, frekvence, TX/CAD/RX, ToA.
#include <stdio.h>
#include <string.h>
#include <vector>
#include "sx1262.h"

using namespace sn::sx;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

// Mock čipu: zaznamená SPI transakce, IRQ status je řízen testem.
struct MockHal : Hal {
  std::vector<std::vector<uint8_t>> log;
  uint16_t irq = 0;               // co vrátí GetIrqStatus
  uint16_t irq_after_tx = IRQ_TX_DONE;
  uint16_t irq_after_cad = 0;
  bool tx_started = false;
  uint32_t now = 0;
  void spi_transfer(const uint8_t* tx, uint8_t* rx, size_t n) override {
    log.emplace_back(tx, tx + n);
    memset(rx, 0, n);
    if (n >= 1 && tx[0] == 0x12 && n >= 4) {          // GetIrqStatus → status, msb, lsb
      rx[2] = uint8_t(irq >> 8); rx[3] = uint8_t(irq);
    }
    if (n >= 1 && tx[0] == 0x83) { tx_started = true; irq = irq_after_tx; }   // SetTx → hotovo
    if (n >= 1 && tx[0] == 0x02) { irq = 0; }                                 // ClearIrq
    if (n >= 1 && tx[0] == 0xC5) { irq = irq_after_cad; }                     // SetCad → výsledek CAD
  }
  bool busy() override { return false; }
  bool dio1() override { return irq != 0; }
  void reset() override {}
  void delay_us(uint32_t) override { now += 1; }
  uint32_t millis() override { return now; }
  bool has(uint8_t op) const { for (auto& v : log) if (!v.empty() && v[0] == op) return true; return false; }
  const std::vector<uint8_t>* find(uint8_t op) const { for (auto& v : log) if (!v.empty() && v[0] == op) return &v; return nullptr; }
};

int main() {
  // 1) Frekvence 869.525 MHz: FRF = f * 2^25 / 32 MHz = 0x36_E1_6B_6F? spočteno níže
  {
    MockHal h; Sx1262 r(h); LoraConfig c;
    CHECK(r.begin(c) == Status::OK);
    const auto* f = h.find(0x86);
    CHECK(f != nullptr && f->size() == 5);
    const uint32_t frf = (uint32_t(f->at(1)) << 24) | (uint32_t(f->at(2)) << 16) | (uint32_t(f->at(3)) << 8) | f->at(4);
    const uint32_t expect = uint32_t((uint64_t(869525000ULL) << 25) / 32000000ULL);
    CHECK(frf == expect);
    CHECK(h.has(0x8A) && h.has(0x95) && h.has(0x8E));   // packet type, PA, TX params
    CHECK(h.has(0x98));                                  // calibrate image
  }
  // 2) Nevalidní parametry se odmítnou dřív, než se cokoli pošle čipu
  {
    MockHal h; Sx1262 r(h); LoraConfig c; c.sf = 13;
    CHECK(r.begin(c) == Status::BAD_PARAM);
    CHECK(h.log.empty());
  }
  // 3) Modulace: SF9 / 125 kHz / CR 4/5 → 0x09 0x04 0x01 0x00
  {
    MockHal h; Sx1262 r(h); LoraConfig c;
    r.begin(c);
    const auto* m = h.find(0x8B);
    CHECK(m && m->size() == 5 && m->at(1) == 9 && m->at(2) == 0x04 && m->at(3) == 1 && m->at(4) == 0);
    // SF11 / 125 kHz → LDRO zapnut
    LoraConfig c2; c2.sf = 11; h.log.clear(); r.begin(c2);
    m = h.find(0x8B);
    CHECK(m && m->at(4) == 1);
  }
  // 4) Odeslání: WriteBuffer s payloadem, SetTx, čekání na TxDone
  {
    MockHal h; Sx1262 r(h); LoraConfig c; r.begin(c);
    h.log.clear();
    const uint8_t msg[5] = {'h','e','l','l','o'};
    CHECK(r.transmit(msg, 5, 1000) == Status::OK);
    const auto* wb = h.find(0x0E);
    CHECK(wb && wb->size() == 1 + 1 + 5 && wb->at(1) == 0 && memcmp(wb->data() + 2, msg, 5) == 0);
    CHECK(h.tx_started);
  }
  // 5) TX bez odezvy → timeout, ne falešný úspěch
  {
    MockHal h; h.irq_after_tx = 0; Sx1262 r(h); LoraConfig c; r.begin(c);
    const uint8_t msg[1] = {1};
    CHECK(r.transmit(msg, 1, 5) == Status::TX_TIMEOUT);
  }
  // 6) CAD: obsazený kanál vs. volný
  {
    LoraConfig c;
    bool busy = false;
    MockHal hb; hb.irq_after_cad = IRQ_CAD_DONE | IRQ_CAD_DETECTED; Sx1262 rb(hb); rb.begin(c);
    CHECK(rb.channel_busy(busy, 50) == Status::OK);
    CHECK(busy);
    MockHal hf; hf.irq_after_cad = IRQ_CAD_DONE; Sx1262 rf(hf); rf.begin(c);
    CHECK(rf.channel_busy(busy, 50) == Status::OK);
    CHECK(!busy);
  }
  // 7) Čas vysílání shodný s mesh_core (SF9, 125 kHz, CR 1, 20 B ≈ 205 ms)
  {
    MockHal h; Sx1262 r(h); LoraConfig c; r.begin(c);
    const uint32_t toa = r.time_on_air_us(20);
    CHECK(toa > 183000 && toa < 186000);   // ručně: 49.4 ms preambule + 135.2 ms payload
  }
  printf("sx1262: %s\n", g_fail ? "FAILED" : "all passed");
  return g_fail ? 1 : 0;
}
