// SPDX-License-Identifier: GPL-3.0-or-later
// Sdílená SPI sběrnice s mutexem: SX1262 a W5500 nesmí běžet současně.
#pragma once
#include <Arduino.h>
#include <SPI.h>

namespace sn {

class SpiBus {
 public:
  void begin(int sck, int miso, int mosi) { spi_.begin(sck, miso, mosi); mtx_ = xSemaphoreCreateMutex(); }
  // RAII zámek na dobu jedné transakce včetně CS.
  class Lock {
   public:
    Lock(SpiBus& b, int cs) : b_(b), cs_(cs) {
      xSemaphoreTake(b_.mtx_, portMAX_DELAY);
      b_.spi_.beginTransaction(SPISettings(8000000, MSBFIRST, SPI_MODE0));
      digitalWrite(cs_, LOW);
    }
    ~Lock() { digitalWrite(cs_, HIGH); b_.spi_.endTransaction(); xSemaphoreGive(b_.mtx_); }
    uint8_t xfer(uint8_t v) { return b_.spi_.transfer(v); }
   private:
    SpiBus& b_; int cs_;
  };
 private:
  SPIClass spi_{FSPI};
  SemaphoreHandle_t mtx_ = nullptr;
};

}  // namespace sn
