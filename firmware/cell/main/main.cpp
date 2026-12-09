// SPDX-License-Identifier: GPL-3.0-or-later
// fw-cell: buňka / brána (ESP-IDF). Inicializace jádra a rádia SX1262 (868 MHz).
#include <stdio.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "mesh_core.h"
#include "sx1262_idf.h"

static const char* TAG = "cell";

// Piny XIAO ESP32-S3 pro SX1262 (upravit dle zapojení desky)
static const sn::sx::IdfPins kLoraPins = {
    .sck = GPIO_NUM_7, .mosi = GPIO_NUM_9, .miso = GPIO_NUM_8,
    .nss = GPIO_NUM_41, .rst = GPIO_NUM_42, .busy = GPIO_NUM_40, .dio1 = GPIO_NUM_39,
    .spi_host = 1, .freq_khz = 4000,
};

extern "C" void app_main(void) {
  sn::CellFsm fsm;
  fsm.begin(uint32_t(esp_timer_get_time() / 1000));
  ESP_LOGI(TAG, "fw-cell start, FSM mode=%s", sn::mode_name(fsm.mode()));

  static sn::sx::IdfHal hal(kLoraPins);
  if (hal.init() != ESP_OK) { ESP_LOGE(TAG, "SPI/GPIO init selhal"); return; }
  static sn::sx::Sx1262 radio(hal);
  if (radio.begin(sn::sx::LoraConfig{}) != sn::sx::Status::OK) {
    ESP_LOGE(TAG, "SX1262 begin selhal (zkontroluj zapojení / BUSY)");
    return;
  }
  ESP_LOGI(TAG, "SX1262 OK, 869.525 MHz, SF9/125k");
}
