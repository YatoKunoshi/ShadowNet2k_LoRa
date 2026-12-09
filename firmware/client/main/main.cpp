// SPDX-License-Identifier: GPL-3.0-or-later
// fw-client: koncový uzel (ESP-IDF). Zatím kostra: start, inicializace jádra.
#include <stdio.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "cell_select.h"

static const char* TAG = "client";

extern "C" void app_main(void) {
  sn::CellSelector sel(6, 180000UL);
  ESP_LOGI(TAG, "fw-client start, 2.4 GHz radio OFF (service mode disabled)");
  (void)sel;
}
