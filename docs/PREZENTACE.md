# ShadowNet2k – hybridní mesh síť (prezentace)

---

## 1. Problém
* Odolná síť, která přežije výpadek internetu i páteře
* Koncová zařízení na 868 MHz LoRa, nízká spotřeba, dlouhý dosah
* Lokální provoz musí fungovat i v ostrovním režimu

---

## 2. Dva firmwary, jeden protokol
* **fw-cell** – brána s automatickým výběrem režimu
* **fw-client** – koncový uzel, 2,4 GHz jen pro servis
* Společný `proto_codec` a `mesh_core`

---

## 3. Adresa 0xRRXXXXXX
* R_hi (stav) · R_lo (geoID) · sektor · podsektor · buňka
* Rezervované: `0xFFFFFFFE` ostrov, `0xFFFFFFFF` broadcast

---

## 4. Režimy buňky
1. **IP/VPN** – přímá páteř přes W5500
2. **ESP-NOW LR** – až 4 skoky bez IP
3. **868 MHz repeater** – přes sousední buňku
4. **Ostrov** – lokální provoz, beacon `0xFFFFFFFE`

Přechody s hysterezí a heartbeat timeouty.

---

## 5. Pravidla éteru
* LBT / CAD, RX-first
* 10 % ToA v klouzavém okně
* Deduplikace, TTL, hop limit

---

## 6. Ověřeno
* 58 nativních testů (`make -C test/host`)
* Scénář výpadků: IP → ESP-NOW (3 skoky) → repeater → ostrov → návrat
* Zátěž ostrova: 2 h provozu, ToA nikdy nad 10 %

---

## 7. Co zbývá
* Ovladače SX1262 (RadioLib), ESP-NOW LR, BT/Wi-Fi AP
* Kompilace a měření na reálných XIAO ESP32-S3
* Měření dosahu a ToA v terénu
