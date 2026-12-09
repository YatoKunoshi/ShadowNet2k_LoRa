// SPDX-License-Identifier: GPL-3.0-or-later
// Ovladač Semtech SX1262 (LoRa, 868 MHz). Čistá logika nad abstraktním HAL,
// takže se dá testovat na hostu (mock). ESP-IDF implementace HAL je v sx1262_idf.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace sn {
namespace sx {

// Hardwarová abstrakce (SPI + GPIO + čas). Implementace: ESP-IDF nebo mock.
class Hal {
 public:
  virtual ~Hal() = default;
  // Celá transakce: CS low, odešli tx[0..n), přečti rx[0..n), CS high.
  virtual void spi_transfer(const uint8_t* tx, uint8_t* rx, size_t n) = 0;
  virtual bool busy() = 0;                  // BUSY pin (1 = čip zaneprázdněn)
  virtual bool dio1() = 0;                  // DIO1 (IRQ) pin
  virtual void reset() = 0;                 // hardwarový reset (RST pin)
  virtual void delay_us(uint32_t us) = 0;
  virtual uint32_t millis() = 0;
};

// IRQ bity (SetDioIrqParams / GetIrqStatus)
enum Irq : uint16_t {
  IRQ_TX_DONE = 0x0001, IRQ_RX_DONE = 0x0002, IRQ_PREAMBLE = 0x0004,
  IRQ_CRC_ERR = 0x0040, IRQ_TIMEOUT = 0x0200,
  IRQ_CAD_DONE = 0x0080, IRQ_CAD_DETECTED = 0x0100,
};

struct LoraConfig {
  uint32_t freq_hz = 869525000;   // střed 869.4–869.65 MHz (10% sub-pásmo)
  int8_t   tx_power_dbm = 14;     // limit podle regionu; 22 dBm jen s PA konfigurací
  uint8_t  sf = 9;                // 7..12
  uint32_t bw_hz = 125000;        // 125000 / 250000 / 500000
  uint8_t  cr = 1;                // 1..4 → 4/5..4/8
  uint16_t preamble = 8;
  bool     crc = true;
  uint16_t sync_word = 0x1424;    // privátní síť (ne LoRaWAN 0x3444)
};

enum class Status : uint8_t { OK = 0, BUSY_TIMEOUT, BAD_PARAM, TX_TIMEOUT, RX_ERROR };

class Sx1262 {
 public:
  explicit Sx1262(Hal& hal) : hal_(hal) {}

  // Reset, standby, kalibrace pro 863–870 MHz, LoRa režim, parametry z cfg.
  Status begin(const LoraConfig& cfg);
  // Odeslání rámce; čeká na IRQ_TX_DONE nebo timeout. Vrací OK po odvysílání.
  Status transmit(const uint8_t* data, size_t len, uint32_t timeout_ms);
  // CAD: true = kanál obsazen, false = volný. Status při chybě.
  Status channel_busy(bool& busy, uint32_t timeout_ms);
  // Příjem: spustí RX a vrátí OK, pokud přišel rámec (len, rssi, snr v out).
  Status receive(uint8_t* buf, size_t buf_cap, size_t& len, int16_t& rssi_dbm, int8_t& snr_db,
                 uint32_t timeout_ms);
  // Spočítané ToA (µs) pro aktuální konfiguraci a délku payloadu (Semtech AN1200.13).
  uint32_t time_on_air_us(size_t payload_len) const;

  const LoraConfig& config() const { return cfg_; }

  // ---- nízkoúrovňové příkazy (public kvůli testům) ----
  Status cmd(uint8_t opcode, const uint8_t* args, size_t n, uint8_t* out = nullptr, size_t out_n = 0);
  Status write_reg(uint16_t addr, const uint8_t* data, size_t n);
  Status wait_irq(uint16_t mask, uint32_t timeout_ms, uint16_t& irq_out);
  uint16_t irq_status();
  Status clear_irq(uint16_t mask);

 private:
  Status wait_not_busy(uint32_t timeout_ms);
  Status set_modulation_and_packet(size_t payload_len, bool header_implicit);
  Hal& hal_;
  LoraConfig cfg_{};
};

}  // namespace sx
}  // namespace sn
