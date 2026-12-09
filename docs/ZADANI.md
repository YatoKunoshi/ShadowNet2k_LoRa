# Zadání: hybridní mesh síť ShadowNet2k (XIAO ESP32-S3)

## 1. Cíl
Odolná, hierarchicky směrovaná síť s podporou ostrovního provozu. Dva firmwary se společným protokolem:

1. **`fw-cell`** – buňka / brána, automaticky volí konektivní režim podle dostupného spojení.
2. **`fw-client`** – koncový uzel: 868 MHz LoRa k buňce, 2,4 GHz (BLE nebo Wi-Fi AP) jen pro servis.

Součástí je **služba (server)** na Oracle Cloud Always Free (AMD, x86_64), která přijímá data buněk, hostí RSS a mini web a zobrazuje stav sítě.

## 2. Provozní pravidla (všechny uzly)
- **LBT / CAD před každým TX**, RX-first. Nikdy nevysílat naslepo.
- **10 % ToA na 868 MHz** v klouzavém okně; 10 % rezerva jen pro prioritní rámce.
- **Deduplikace** `(src_node, msg_id)` a **TTL** přes `hop_count` / `hop_limit`.
- **Strop 4 skoků** na ESP-NOW LR bez IP uplinku.

## 3. Adresování `0xRRXXXXXX`
- `31..28` R_hi stav buňky · `27..24` R_lo geoID · `23..16` sektor · `15..8` podsektor · `7..0` buňka.
- Rezervováno: `0xFFFFFFFE` beacon ostrova, `0xFFFFFFFF` broadcast, `site_id == 0` lokální buňka.

## 4. Firmware `fw-cell`
- **Hardware:** XIAO ESP32-S3, SX1262 (868 MHz), ESP-NOW LR (2,4 GHz), W5500 Ethernet (autodetekce při startu).
- **Režimy** (automatická volba s hysterezí a heartbeat timeouty):
  1. `IP_VPN` – přímý uplink přes W5500 do služby (WireGuard tunel).
  2. `ESP-NOW LR` – uplink přes sousední buňku, max. 4 skoky bez IP.
  3. `LORA_REPEATER` – přes sousední buňku na 868 MHz.
  4. `ISLAND` – lokální provoz funguje, globální se do éteru neodesílá; beacon `0xFFFFFFFE`.

## 5. Firmware `fw-client`
- 868 MHz LoRa k buňce: poslech beaconů, výběr buňky, registrace, data.
- 2,4 GHz BLE nebo Wi-Fi AP **vypnuto ve výchozím stavu**; zapnutí tlačítkem, po 10 min se vypne samo.
- Na zapnutém 2,4 GHz běží **webová aplikace** (viz §7).

## 6. Bezpečnost
- Hlavička zůstává čitelná pro směrování; **šifruje se jen payload** (ChaCha20-Poly1305, hlavička jako AAD).
- Klíče: X25519 handshake, HKDF-SHA256; oddělené štítky pro PtP a klient ↔ služba.
- Služba: příjem jen přes WireGuard tunel, firewall, SSH jen s klíčem.

## 7. Webová aplikace v klientovi
Nastavení zařízení a sítě, chat (šifrovaně), sdílení, mini web, RSS, přehled stavu sítě. Přístup jen po přihlášení.

## 8. Služba (server)
- **Platforma:** Oracle Cloud Always Free, instance VM.Standard.E2.1.Micro (AMD, x86_64, 1 GB RAM).
- Přijímá šifrované payloady od buněk, ukládá stav sítě, hostí RSS a mini web klientů.
- Původní varianta na Orange Pi Zero (256 MB, boot z USB HDD) byla **zrušena**.

## 9. Postup a testování
- Každá část má issue, větev `feat/<issue>-<název>`, draft PR.
- Sloučení jen se zelenou CI, splněnými kritérii a testem nového chování.
- Testy: host (C++), simulace sítě (více uzlů), kompilace firmwaru (PlatformIO), hardware (2–3× XIAO ESP32-S3 s SX1262).
- Podrobnosti v `docs/PROCESS.md`.

## 10. Stav
Viz issues na GitHubu. Hotovo: protokol, ToA, dedup, směrování, FSM, výběr buňky, ChaCha20-Poly1305, X25519, SHA-256/HKDF, šifrování payloadu, politika vysílání CAD/LBT.
