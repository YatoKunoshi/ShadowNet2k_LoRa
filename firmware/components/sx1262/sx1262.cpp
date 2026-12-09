// SPDX-License-Identifier: GPL-3.0-or-later
#include "sx1262.h"
#include <string.h>

namespace sn {
namespace sx {

namespace {
// Opcodes (SX1262 datasheet, kap. 13)
constexpr uint8_t OP_SET_STANDBY = 0x80, OP_SET_RX = 0x82, OP_SET_TX = 0x83;
constexpr uint8_t OP_SET_CAD = 0xC5, OP_SET_CAD_PARAMS = 0x88;
constexpr uint8_t OP_CALIBRATE = 0x89, OP_CALIBRATE_IMAGE = 0x98;
constexpr uint8_t OP_SET_PACKET_TYPE = 0x8A, OP_SET_RF_FREQ = 0x86;
constexpr uint8_t OP_SET_PA_CONFIG = 0x95, OP_SET_TX_PARAMS = 0x8E;
constexpr uint8_t OP_SET_MOD = 0x8B, OP_SET_PKT = 0x8C;
constexpr uint8_t OP_SET_DIO_IRQ = 0x08, OP_CLEAR_IRQ = 0x02, OP_GET_IRQ = 0x12;
constexpr uint8_t OP_RX_BUF_STATUS = 0x13, OP_PKT_STATUS = 0x14;
constexpr uint8_t OP_WRITE_BUF = 0x0E, OP_READ_BUF = 0x1E;
constexpr uint8_t OP_WRITE_REG = 0x0D, OP_SET_REGULATOR = 0x96;
constexpr uint8_t OP_GET_STATUS = 0xC0;
constexpr uint16_t REG_SYNC_MSB = 0x0740, REG_OCP = 0x08E7;
constexpr uint32_t XTAL_HZ = 32000000UL;

uint8_t bw_code(uint32_t bw) {
  switch (bw) { case 125000: return 0x04; case 250000: return 0x05; case 500000: return 0x06; default: return 0; }
}
}  // namespace

Status Sx1262::wait_not_busy(uint32_t timeout_ms) {
  const uint32_t t0 = hal_.millis();
  while (hal_.busy()) {
    if (hal_.millis() - t0 > timeout_ms) return Status::BUSY_TIMEOUT;
    hal_.delay_us(10);
  }
  return Status::OK;
}

Status Sx1262::cmd(uint8_t op, const uint8_t* args, size_t n, uint8_t* out, size_t out_n) {
  if (wait_not_busy(100) != Status::OK) return Status::BUSY_TIMEOUT;
  uint8_t tx[1 + 256 + 1] = {0};
  uint8_t rx[sizeof tx] = {0};
  if (n + 1 > sizeof tx) return Status::BAD_PARAM;
  tx[0] = op;
  if (n) memcpy(tx + 1, args, n);
  // výstup (kromě status bajtu) se čte za příkazem; NOP = 0x00
  hal_.spi_transfer(tx, rx, 1 + n + (out_n ? out_n + 1 : 0));
  if (out && out_n) memcpy(out, rx + 1 + n + 1, out_n);
  return Status::OK;
}

Status Sx1262::write_reg(uint16_t addr, const uint8_t* data, size_t n) {
  uint8_t a[2 + 16];
  if (n > 16) return Status::BAD_PARAM;
  a[0] = uint8_t(addr >> 8); a[1] = uint8_t(addr);
  memcpy(a + 2, data, n);
  return cmd(OP_WRITE_REG, a, 2 + n);
}

uint16_t Sx1262::irq_status() {
  uint8_t out[2] = {0, 0};
  cmd(OP_GET_IRQ, nullptr, 0, out, 2);
  return uint16_t((out[0] << 8) | out[1]);
}

Status Sx1262::clear_irq(uint16_t mask) {
  uint8_t a[2] = {uint8_t(mask >> 8), uint8_t(mask)};
  return cmd(OP_CLEAR_IRQ, a, 2);
}

Status Sx1262::wait_irq(uint16_t mask, uint32_t timeout_ms, uint16_t& irq_out) {
  const uint32_t t0 = hal_.millis();
  for (;;) {
    const uint16_t s = irq_status();
    if (s & mask) { irq_out = s; return Status::OK; }
    if (hal_.millis() - t0 > timeout_ms) { irq_out = s; return Status::TX_TIMEOUT; }
    hal_.delay_us(200);
  }
}

Status Sx1262::begin(const LoraConfig& cfg) {
  if (cfg.sf < 7 || cfg.sf > 12 || !bw_code(cfg.bw_hz) || cfg.cr < 1 || cfg.cr > 4) return Status::BAD_PARAM;
  cfg_ = cfg;
  hal_.reset();
  hal_.delay_us(2000);
  if (wait_not_busy(200) != Status::OK) return Status::BUSY_TIMEOUT;

  uint8_t a[2];
  a[0] = 0x00; cmd(OP_SET_STANDBY, a, 1);                       // STDBY_RC
  a[0] = 0x01; cmd(OP_SET_REGULATOR, a, 1);                     // DC-DC regulátor
  a[0] = 0x7F; cmd(OP_CALIBRATE, a, 1);                         // kalibrace všech bloků
  a[0] = 0xD7; a[1] = 0xD8; cmd(OP_CALIBRATE_IMAGE, a, 2);      // pásmo 863–870 MHz
  a[0] = 0x01; cmd(OP_SET_PACKET_TYPE, a, 1);                   // LoRa

  const uint32_t frf = uint32_t((uint64_t(cfg.freq_hz) << 25) / XTAL_HZ);   // RF frekvence
  uint8_t f[4] = {uint8_t(frf >> 24), uint8_t(frf >> 16), uint8_t(frf >> 8), uint8_t(frf)};
  cmd(OP_SET_RF_FREQ, f, 4);

  // PA pro SX1262 (paEnable 0x04, deviceSel 0x00 = SX1262, paLut 0x01, +14 dBm; OCP 60 mA)
  uint8_t pa[4] = {0x04, 0x00, 0x00, 0x01};
  cmd(OP_SET_PA_CONFIG, pa, 4);
  uint8_t ocp = 0x18; write_reg(REG_OCP, &ocp, 1);
  int8_t p = cfg.tx_power_dbm < -9 ? -9 : (cfg.tx_power_dbm > 14 ? 14 : cfg.tx_power_dbm);
  uint8_t tp[2] = {uint8_t(p), 0x04};                           // výkon, rampa 200 µs
  cmd(OP_SET_TX_PARAMS, tp, 2);

  uint8_t sw[2] = {uint8_t(cfg.sync_word >> 8), uint8_t(cfg.sync_word)};
  write_reg(REG_SYNC_MSB, sw, 2);

  // IRQ: TxDone, RxDone, Timeout, CrcErr, CadDone, CadDetected → na DIO1
  const uint16_t irqs = IRQ_TX_DONE | IRQ_RX_DONE | IRQ_TIMEOUT | IRQ_CRC_ERR | IRQ_CAD_DONE | IRQ_CAD_DETECTED;
  uint8_t d[8] = {uint8_t(irqs >> 8), uint8_t(irqs), uint8_t(irqs >> 8), uint8_t(irqs), 0, 0, 0, 0};
  cmd(OP_SET_DIO_IRQ, d, 8);
  clear_irq(0xFFFF);
  return set_modulation_and_packet(0, false);
}

Status Sx1262::set_modulation_and_packet(size_t payload_len, bool implicit) {
  const uint8_t ldro = (cfg_.sf >= 11 && cfg_.bw_hz == 125000) ? 1 : 0;   // low data rate optimize
  uint8_t m[4] = {cfg_.sf, bw_code(cfg_.bw_hz), uint8_t(cfg_.cr), ldro};
  cmd(OP_SET_MOD, m, 4);
  uint8_t k[6] = {uint8_t(cfg_.preamble >> 8), uint8_t(cfg_.preamble),
                  uint8_t(implicit ? 1 : 0), uint8_t(payload_len),
                  uint8_t(cfg_.crc ? 1 : 0), 0x00};          // standardní IQ
  cmd(OP_SET_PKT, k, 6);
  return Status::OK;
}

Status Sx1262::transmit(const uint8_t* data, size_t len, uint32_t timeout_ms) {
  if (len == 0 || len > 255) return Status::BAD_PARAM;
  set_modulation_and_packet(len, false);
  uint8_t sb[1] = {0x00};
  cmd(OP_SET_STANDBY, sb, 1);
  uint8_t wb[256 + 1] = {0};
  wb[0] = 0x00;                                               // offset TX bufferu
  memcpy(wb + 1, data, len);
  cmd(OP_WRITE_BUF, wb, 1 + len);
  clear_irq(0xFFFF);
  uint8_t t[3] = {0, 0, 0};                                   // bez timeoutu v čipu (řeší host)
  cmd(OP_SET_TX, t, 3);
  uint16_t s = 0;
  if (wait_irq(IRQ_TX_DONE | IRQ_TIMEOUT, timeout_ms, s) != Status::OK) return Status::TX_TIMEOUT;
  clear_irq(0xFFFF);
  return (s & IRQ_TX_DONE) ? Status::OK : Status::TX_TIMEOUT;
}

Status Sx1262::channel_busy(bool& busy, uint32_t timeout_ms) {
  // CAD parametry pro SF9/125 kHz (Semtech doporučení): 2 symboly, peak 22, min 10
  uint8_t cp[7] = {0x01 /*CadOnSymbols 2*/, 22, 10, 0x00 /*exit: CAD only*/, 0, 0, 0};
  cmd(OP_SET_CAD_PARAMS, cp, 7);
  clear_irq(0xFFFF);
  cmd(OP_SET_CAD, nullptr, 0);
  uint16_t s = 0;
  if (wait_irq(IRQ_CAD_DONE, timeout_ms, s) != Status::OK) return Status::TX_TIMEOUT;
  busy = (s & IRQ_CAD_DETECTED) != 0;
  clear_irq(0xFFFF);
  return Status::OK;
}

Status Sx1262::receive(uint8_t* buf, size_t cap, size_t& len, int16_t& rssi, int8_t& snr, uint32_t timeout_ms) {
  set_modulation_and_packet(255, false);
  clear_irq(0xFFFF);
  uint8_t rt[3] = {0, 0, 0};                                  // kontinuální RX ne, jednorázový s timeoutem na hostu
  cmd(OP_SET_RX, rt, 3);
  uint16_t s = 0;
  if (wait_irq(IRQ_RX_DONE | IRQ_TIMEOUT | IRQ_CRC_ERR, timeout_ms, s) != Status::OK) return Status::RX_ERROR;
  if (!(s & IRQ_RX_DONE) || (s & IRQ_CRC_ERR)) { clear_irq(0xFFFF); return Status::RX_ERROR; }
  uint8_t rb[2] = {0, 0};
  cmd(OP_RX_BUF_STATUS, nullptr, 0, rb, 2);
  len = rb[0] < cap ? rb[0] : cap;
  // čtení bufferu: READ_BUF(offset) + NOP
  uint8_t rd[2] = {OP_READ_BUF, rb[1]};
  uint8_t tx[2 + 256] = {0}, rx[2 + 256] = {0};
  memcpy(tx, rd, 2);
  hal_.spi_transfer(tx, rx, 3 + len);
  memcpy(buf, rx + 3, len);
  uint8_t ps[3] = {0, 0, 0};
  cmd(OP_PKT_STATUS, nullptr, 0, ps, 3);
  rssi = int16_t(-int(ps[0]) / 2);
  snr = int8_t(ps[1]) / 4;
  clear_irq(0xFFFF);
  return Status::OK;
}

uint32_t Sx1262::time_on_air_us(size_t payload_len) const {
  // Stejný výpočet jako lib/mesh_core (AN1200.13)
  const uint64_t tsym_ns = (uint64_t(1) << cfg_.sf) * 1000000000ULL / cfg_.bw_hz;
  const int de = (cfg_.sf >= 11 && cfg_.bw_hz == 125000) ? 1 : 0;
  int num = 8 * int(payload_len) - 4 * cfg_.sf + 28 + (cfg_.crc ? 16 : 0);
  int den = 4 * (cfg_.sf - 2 * de);
  int ceil_v = num > 0 ? (num + den - 1) / den : 0;
  uint64_t n_payload = 8 + uint64_t(ceil_v) * (cfg_.cr + 4);
  uint64_t t_pre_ns = (uint64_t(cfg_.preamble) * 4 + 17) * tsym_ns / 4;
  return uint32_t((t_pre_ns + n_payload * tsym_ns) / 1000);
}

}  // namespace sx
}  // namespace sn
