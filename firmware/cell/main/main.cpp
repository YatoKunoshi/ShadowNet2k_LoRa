// SPDX-License-Identifier: GPL-3.0-or-later
// fw-cell: buňka / brána (ESP-IDF). Zatím kostra: start, inicializace jádra.
#include <stdio.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "mesh_core.h"

static const char* TAG = "cell";

extern "C" void app_main(void) {
  sn::CellFsm fsm;
  fsm.begin(uint32_t(esp_timer_get_time() / 1000));
  ESP_LOGI(TAG, "fw-cell start, FSM mode=%s", sn::mode_name(fsm.mode()));
}
