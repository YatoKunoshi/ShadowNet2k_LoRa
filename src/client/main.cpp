// SPDX-License-Identifier: GPL-3.0-or-later
// fw-client: koncový uzel. 868 MHz LoRa k buňce; 2,4 GHz (BT / Wi-Fi AP) jen na servis a vypnuto ve výchozím stavu.
#include <Arduino.h>
#include "../common/board_pins.h"
#include "mesh_core.h"

using namespace sn;

static CellSelector g_sel(6, 180000UL);
static ToaBudget g_toa(100, 3600000UL, 10);
static DedupCache<64> g_dedup;

// ---- Servisní 2,4 GHz režim: zapnutí tlačítkem, automatické vypnutí po timeoutu ----
class LocalMgmt2g4 {
 public:
  static constexpr uint32_t kTimeoutMs = 10UL * 60UL * 1000UL;   // 10 min
  void request(bool on, uint32_t now) {
    if (on && !active_) { active_ = true; until_ = now + kTimeoutMs; start_radio(); }
    if (!on && active_) stop();
  }
  void tick(uint32_t now) { if (active_ && int32_t(now - until_) >= 0) stop(); }
  bool active() const { return active_; }
 private:
  void start_radio() { /* TODO: BLE GATT server nebo WiFi.softAP(); výchozí stav = vypnuto */ }
  void stop() { active_ = false; /* TODO: BLE/WiFi deinit, WiFi.mode(WIFI_OFF) */ }
  bool active_ = false; uint32_t until_ = 0;
};
static LocalMgmt2g4 g_mgmt;
static uint32_t g_btn_t = 0; static bool g_btn_last = true;

void setup() {
  Serial.begin(115200);
  pinMode(PIN_SERVICE_BTN, INPUT_PULLUP);
  pinMode(PIN_LORA_NSS, OUTPUT); digitalWrite(PIN_LORA_NSS, HIGH);
  // TODO: SX1262 init (RadioLib), LoRa 868 MHz, sync word privátní
  Serial.println("[client] start, 2.4 GHz radio OFF");
}

void loop() {
  const uint32_t now = millis();
  bool btn = digitalRead(PIN_SERVICE_BTN);
  if (btn != g_btn_last && millis() - g_btn_t > 50) {        // debounce
    g_btn_last = btn; g_btn_t = millis();
    if (!btn) g_mgmt.request(!g_mgmt.active(), now);
  }
  g_mgmt.tick(now);
  // TODO: příjem beaconů → g_sel.on_beacon(...); g_sel.evaluate(now)
  // TODO: registrace do vybrané buňky (MSG_JOIN), odesílání dat s ToA kontrolou
  delay(20);
}
