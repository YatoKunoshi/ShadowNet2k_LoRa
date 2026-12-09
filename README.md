# ShadowNet2k_LoRa

Hybridní mesh síť na Seeed XIAO ESP32-S3 (`fw-cell`, `fw-client`) se společným protokolem a serverovou službou.
Zadání: `docs/ZADANI.md`. Protokol: `docs/PROTOCOL.md`. Postup: `docs/PROCESS.md`.

## Build

* Testy jádra (host): `make -C test/host run`
* Firmware (ESP-IDF v5.5.x, nativně):
  ```bash
  . $IDF_PATH/export.sh
  cd firmware/cell   && idf.py set-target esp32s3 && idf.py build
  cd firmware/client && idf.py set-target esp32s3 && idf.py build
  ```

Hybridní mesh síť pro **Seeed Studio XIAO ESP32-S3** se dvěma firmwary a společným protokolem:

| Firmware | Role | Rádia |
|---|---|---|
| `fw-cell` | Buňka / brána, automatická volba režimu | SX1262 868 MHz, ESP-NOW LR 2,4 GHz, W5500 Ethernet |
| `fw-client` | Koncový uzel, servis | SX1262 868 MHz, BT / Wi-Fi AP 2,4 GHz (jen na žádost, s timeoutem) |

## Režimy buňky (automatický přepínač)

`IP/VPN` → `ESP-NOW LR (≤ 4 skoky bez IP)` → `868 MHz LoRa repeater přes sousední buňku` → `ISLAND`

Přechody mají hysterezi (`hold_up`, `hold_down`, `min_dwell`) a heartbeat timeouty. Ostrov zachovává lokální provoz; globální provoz se do éteru neodesílá.

## Adresa `0xRRXXXXXX`

* `31..28` R_hi – stav buňky · `27..24` R_lo – geoID · `23..16` sektor · `15..8` podsektor · `7..0` buňka
* `0xFFFFFFFE` = MSG_BEACON ostrova, `0xFFFFFFFF` = broadcast, `site_id == 0` = lokální buňka

## Pravidla provozu

* LBT / CAD před každým TX, RX-first
* 10 % ToA na 868 MHz v klouzavém hodinovém okně, 10 % rezerva jen pro prioritní rámce
* Deduplikace `(src_node, msg_id)`, TTL přes `hop_count / hop_limit`
* Strop 4 skoků na ESP-NOW LR bez IP

## Struktura

```
lib/proto_codec    adresy, rámce, CRC16, MSG_BEACON, heartbeat (čistý C++)
lib/mesh_core      ToA budget, dedup, reachability + směrování, FSM, výběr buňky (čistý C++)
lib/hal_spi_bus    mutexem chráněná SPI sběrnice
src/cell           fw-cell (main.cpp, W5500 autodetekce)
src/client         fw-client (main.cpp, servisní 2,4 GHz režim s timeoutem)
test/host          nativní testy (58 kontrol: adresy, rámce, ToA, FSM failover, ostrov, zátěž)
docs/              prezentace
```

## Build a testy

Nativní testy (bez hardwaru):

```bash
make -C test/host
```

Firmware (PlatformIO):

```bash
pio run -e fw-cell
pio run -e fw-client
```

## Stav

* Hotovo a ověřeno nativními testy: protokol, ToA, dedup, směrování, FSM včetně scénáře výpadků, výběr buňky, zátěž ostrova.
* Kostra firmwaru: piny, SPI mutex, W5500 autodetekce, smyčky. **Ovladače SX1262 (RadioLib), ESP-NOW LR a BT/Wi-Fi AP jsou označené `TODO` a zatím nejsou na hardwaru ověřené.**
* Kompilace firmwaru pro ESP32-S3 zatím nebyla spuštěna (chybí toolchain PlatformIO v tomto prostředí).

## Licence

GPL-3.0, viz [LICENSE](LICENSE).
