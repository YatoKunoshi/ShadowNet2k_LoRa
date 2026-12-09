// SPDX-License-Identifier: GPL-3.0-or-later
#include "sx1262_idf.h"
#include <string.h>
#include "esp_rom_sys.h"
#include "esp_timer.h"

namespace sn {
namespace sx {

IdfHal::IdfHal(const IdfPins& p) : p_(p) {}

esp_err_t IdfHal::init() {
  spi_bus_config_t bus = {};
  bus.mosi_io_num = p_.mosi;
  bus.miso_io_num = p_.miso;
  bus.sclk_io_num = p_.sck;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.max_transfer_sz = 300;
  esp_err_t err = spi_bus_initialize(static_cast<spi_host_device_t>(p_.spi_host), &bus, SPI_DMA_CH_AUTO);
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;   // už inicializovaná sběrnice je OK

  spi_device_interface_config_t dev = {};
  dev.clock_speed_hz = p_.freq_khz * 1000;
  dev.mode = 0;                       // SX1262: CPOL 0, CPHA 0
  dev.spics_io_num = -1;              // NSS řídíme sami (BUSY musí být nízko před CS)
  dev.queue_size = 1;
  err = spi_bus_add_device(static_cast<spi_host_device_t>(p_.spi_host), &dev, &dev_);
  if (err != ESP_OK) return err;

  gpio_config_t out = {};
  out.mode = GPIO_MODE_OUTPUT;
  out.pin_bit_mask = (1ULL << p_.nss) | (1ULL << p_.rst);
  err = gpio_config(&out);
  if (err != ESP_OK) return err;
  gpio_set_level(p_.nss, 1);

  gpio_config_t in = {};
  in.mode = GPIO_MODE_INPUT;
  in.pin_bit_mask = (1ULL << p_.busy) | (1ULL << p_.dio1);
  return gpio_config(&in);
}

void IdfHal::spi_transfer(const uint8_t* tx, uint8_t* rx, size_t n) {
  spi_transaction_t t = {};
  t.length = n * 8;
  t.tx_buffer = tx;
  t.rx_buffer = rx;
  gpio_set_level(p_.nss, 0);
  spi_device_polling_transmit(dev_, &t);
  gpio_set_level(p_.nss, 1);
}

bool IdfHal::busy() { return gpio_get_level(p_.busy) != 0; }
bool IdfHal::dio1() { return gpio_get_level(p_.dio1) != 0; }

void IdfHal::reset() {
  gpio_set_level(p_.rst, 0);
  esp_rom_delay_us(1000);
  gpio_set_level(p_.rst, 1);
}

void IdfHal::delay_us(uint32_t us) { esp_rom_delay_us(us); }
uint32_t IdfHal::millis() { return uint32_t(esp_timer_get_time() / 1000); }

}  // namespace sx
}  // namespace sn
