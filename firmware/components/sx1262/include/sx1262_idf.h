// SPDX-License-Identifier: GPL-3.0-or-later
// ESP-IDF implementace sn::sx::Hal: SPI (spi_master), GPIO (NSS, RST, BUSY, DIO1), čas.
#pragma once
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "sx1262.h"

namespace sn {
namespace sx {

struct IdfPins {
  gpio_num_t sck, mosi, miso, nss, rst, busy, dio1;
  int spi_host;          // SPI2_HOST nebo SPI3_HOST
  int freq_khz;          // 4000–8000
};

class IdfHal : public Hal {
 public:
  explicit IdfHal(const IdfPins& p);
  // Musí se volat před Sx1262::begin. Vrací ESP_OK při úspěchu.
  esp_err_t init();
  void spi_transfer(const uint8_t* tx, uint8_t* rx, size_t n) override;
  bool busy() override;
  bool dio1() override;
  void reset() override;
  void delay_us(uint32_t us) override;
  uint32_t millis() override;

 private:
  IdfPins p_;
  spi_device_handle_t dev_ = nullptr;
};

}  // namespace sx
}  // namespace sn
