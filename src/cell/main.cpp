// SPDX-License-Identifier: GPL-3.0-or-later
// fw-cell: buňka / brána s automatickou volbou režimu (IP/VPN → ESP-NOW LR → 868 LoRa repeater → ostrov).
// Pozn.: tento soubor je kostra integrace; ovladače rádií se napojují přes LinkObservations.
#include <Arduino.h>
#include "../common/board_pins.h"
#include "hal_spi_bus.h"
#include "mesh_core.h"
#include "w5500_detect.h"

using namespace sn;

static SpiBus g_spi;
static CellFsm g_fsm;
static ToaBudget g_toa(100, 3600000UL, 10);   // 10 % / hodinové okno, 10 % rezerva na nouzové rámce
static DedupCache<64> g_dedup;
static ReachabilityTable g_routes;
static LinkObservations g_obs;
static uint32_t g_self_node = 0;
static addr_t g_my_addr = 0;

static void apply_observations() {
  // Ovladače (LoRa RX, ESP-NOW callback, IP heartbeat) plní g_obs; zde jen odvozujeme stav.
  g_my_addr = with_status(g_my_addr, g_fsm.status_nibble());
}

void setup() {
  Serial.begin(115200);
  g_spi.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI);
  pinMode(PIN_ETH_NSS, OUTPUT); digitalWrite(PIN_ETH_NSS, HIGH);
  pinMode(PIN_LORA_NSS, OUTPUT); digitalWrite(PIN_LORA_NSS, HIGH);

  w5500_hw_reset();
  g_obs.w5500_present = w5500_probe(g_spi);
  Serial.printf("[cell] W5500 %s\n", g_obs.w5500_present ? "detected" : "absent");

  g_self_node = uint32_t(ESP.getEfuseMac());
  g_my_addr = make_addr(ST_UNKNOWN, 0x1, 0x01, 0x01, uint8_t(g_self_node & 0xFF));
  g_fsm.begin(millis());
  // TODO: inicializace SX1262 (RadioLib SX1262) + ESP-NOW LR (esp_wifi_set_protocol LR)
}

void loop() {
  const uint32_t now = millis();
  // TODO: LoRa RX (CAD/LBT před TX) → decode_frame → dedup → route → forward (can_forward + ToA)
  // TODO: ESP-NOW RX → heartbeat rodiče → g_obs.lr_hb_ms / lr_parent_hops
  // TODO: IP heartbeat na W5500 → g_obs.ip_hb_ms
  if (g_fsm.update(g_obs, now)) {
    Serial.printf("[cell] mode -> %s\n", mode_name(g_fsm.mode()));
  }
  apply_observations();
  g_routes.expire(now);
  delay(20);
}
