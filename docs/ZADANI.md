# Zadání pro vývoj firmwaru: Hybridní Mesh Síť (XIAO ESP32-S3)

## 1. Cíl a architektura ekosystému
Cílem je vytvořit dva samostatné, ale protokolově kompatibilní firmwary pro **Seeed Studio XIAO ESP32-S3** určené pro odolnou, hierarchicky směrovanou síť s podporou ostrovního provozu:

1. **`fw-cell` (Buňka)** – inteligentní uzel/brána s automatickým výběrem konektivního režimu podle aktuálně dostupného spojení.
2. **`fw-client` (Klient / Endpoint)** – koncový uzel pro lokální/buněčnou komunikaci po 868 MHz LoRa a servisní obsluhu přes 2,4 GHz (BT nebo dočasný Wi-Fi AP).

### Základní provozní pravidla napříč celým systémem
* **Listen Before Talk (LBT) / CAD / RX-first:** Před každým vysíláním (`TX`) proběhne poslech / detekce aktivity kanálu (*Channel Activity Detection* na LoRa, poslech/kontrola kanálu u ostatních vrstev). Nikdy nevysílat naslepo bez kontroly obsazení.
* **10% Time-on-Air (ToA) limit na 868 MHz:** Každý uzel vysílající na 868 MHz LoRa musí v klouzavém časovém okně hlídat součet vysílacích časů tak, aby nepřekročil 10 % ToA. Při vyčerpání rozpočtu se další odesílání (kromě případných přísně omezených nouzových pravidel, pokud jsou definována) pozdrží.
* **Deduplikace a TTL / Hop limit:** Každý směrovaný rámec má jednoznačné ID zprávy / odesílatele a počitadlo skoků (*hop counter*). Duplicitní nebo expirované rámce se zahazují.
* **Strop 4 skoků po ESP-NOW LR bez IP:** Páteřní řetězec přes 2,4 GHz ESP-NOW LR bez vlastního IP uplinku nesmí překročit maximálně 4 skoky.

---

## 2. Adresování a formát slova `0xRRXXXXXX`
Primárním identifikátorem buňky a směrovacího kontextu je 32bitové slovo `0xRRXXXXXX`:

* **Bity `31..28` (`R_hi`, 4 bity):** Stav buňky (16 hodnot) – např. aktivní IP/VPN uplink, uplink přes ESP-NOW LR, 868 MHz repeater přes sousední buňku, ostrovní režim, přetížení ToA/front apod.
* **Bity `27..24` (`R_lo`, 4 bity – `geoID`):** Globální zóna (16 hodnot – kontinenty / oceány / regionální bloky).
* **Bity `23..0` (`XXXXXX`, 24 bitů – `site_id`):** Hierarchický identifikátor buňky / mřížky:
  * **Bity `23..16` (`XX0000`):** 256 hlavních sektorů v rámci `geoID`.
  * **Bity `15..8` (`00xx00`):** 256 podsektorů v rámci hlavního sektoru.
  * **Bity `7..0` (`0000FF`):** 256 lokálních buněk v rámci podsektoru.

### Rezervované a speciální hodnoty
* Vyhradit jasné konstanty pro lokální provoz v rámci buňky (např. `site_id == 0x000000`), všesměrový/globální cíl a signalizaci oddělené buňky v `MSG_BEACON` (`0xFFFFFFFE` tam, kde je vyhrazena pro buňku bez cesty do globální sítě).
* Všechny bitové extrakce (`get_status`, `get_geo_id`, `get_site_id`, `get_sector`, `get_subsector`, `get_cell_leaf`, `make_addr`) zapouzdřit do společného modulu `proto_codec`.

---

## 3. Firmware 1: `fw-cell` (Buňka s automatickou volbou režimu)

### 3.1 Hardware a rozhraní
* **MCU:** XIAO ESP32-S3.
* **Sub-GHz rádio:** Semtech SX1262 (868 MHz LoRa) po SPI (`CS`, `RST`, `BUSY`, `DIO1`).
* **2,4 GHz rádio:** Interní rádio ESP32-S3 v režimu **ESP-NOW LR** (páteřní / mezibuněčné spojení).
* **Ethernet:** **WIZnet W5500** po SPI (`CS`, `RST`, `INT`) – **autodetekován při startu** (a případně periodicky hlídán).

### 3.2 Automatická volba režimu (Stavový automat)
Buňka automaticky volí a přepíná režim podle reálné dostupnosti spojení (s **hysterezí / hold-down časovači**, aby nedocházelo ke kmitání na hraně signálu):

1. **`MODE_IP_VPN` (Přímý IP/VPN uplink):**
   * Aktivuje se, když SPI sonda detekuje W5500, naváže se síťová linka / IP / VPN a projde *heartbeat* páteře.
   * Vypne/potlačí potřebu hledat náhradní uplink, nastaví odpovídající stav v `R_hi` a obsluhuje provoz mezi buňkou (868 MHz / ESP-NOW LR) a IP/VPN páteří.
2. **`MODE_ESPNOW_LR` (Uplink přes 2,4 GHz ESP-NOW LR):**
   * Aktivuje se, když není k dispozici přímý IP/VPN uplink, ale buňka po poslechu najde sousední uzel/bránu s cestou do sítě v rámci limitu **max. 4 skoků** bez IP.
   * Nastaví odpovídající stav v `R_hi`, hlídá *heartbeat* cesty a přeposílá provoz směrem k bráně/páteři.
3. **`MODE_LORA_REPEATER` (868 MHz LoRa repeater přes sousední buňku):**
   * Aktivuje se, když není ani IP/VPN, ani platný ESP-NOW LR uplink, ale buňka na 868 MHz slyší jinou buňku připojenou k síti.
   * Po LBT / RX-first se ohlásí/přihlásí, nastaví stav v `R_hi` a přeposílá provoz přes tuto vedlejší buňku při přísném hlídání 10% ToA, deduplikace a počtu skoků.
4. **`MODE_ISLAND` (868 MHz ostrovní režim):**
   * Aktivuje se, když buňka nemá IP/VPN, nemá ESP-NOW LR uplink a neslyší ani žádnou připojenou sousední buňku na 868 MHz.
   * V `MSG_BEACON` ohlásí ostrovní stav (`0xFFFFFFFE` / příslušný stav v `R_hi`).
   * **Lokální komunikace v rámci buňky zůstává funkční**, zatímco globální provoz / dotazy přes páteř se neodesílají zbytečně do éteru.

### 3.3 Klíčové moduly `fw-cell`
* `hal_spi_bus` – bezpečný sdílený/oddělený přístup na SPI sběrnici (mutexy, správné ovládání `CS` a hardwarových resetů SX1262 a W5500).
* `w5500_autodetect` – detekce přítomnosti a stavu W5500 při bootu; automatické povolení nebo zablokování IP/VPN větví.
* `lora_sx1262` – inicializace, RX/TX, CAD / LBT poslech před vysíláním a účtování 10% ToA.
* `espnow_lr_link` – správa páteřního spojení po ESP-NOW LR, sledování počtu skoků (max. 4 bez IP) a *heartbeat* sousedů.
* `proto_codec` – kódování/dekódování rámců, `MSG_BEACON`, `0xRRXXXXXX` makra a rezervované hodnoty.
* `router_and_reachability` – tabulka dosažitelnosti (`reachability_table`: `mac -> site_id`, RSSI/SNR, čas/TTL), hierarchické směrování podle `geoID` a `site_id` (`XX` / `xx` / `FF`), deduplikace.
* `cell_fsm` – stavový automat přepínání režimů (`IP/VPN` ↔ `ESP-NOW LR` ↔ `868 LoRa Repeater` ↔ `Island`) s hysterezí a *heartbeat* timeouty.

---

## 4. Firmware 2: `fw-client` (Klient / Endpoint)

### 4.1 Hardware a rozhraní
* **MCU:** XIAO ESP32-S3.
* **Sub-GHz rádio:** Semtech SX1262 (868 MHz LoRa) – hlavní komunikační kanál s buňkou.
* **2,4 GHz rádio:** Interní rádio ESP32-S3 – **nepoužívá se pro mesh páteř ani ESP-NOW routování**; slouží výhradně pro lokální **Bluetooth** nebo dočasné **Wi-Fi AP** (konfigurace, diagnostika, servisní přístup).

### 4.2 Chování klienta
* **868 MHz LoRa komunikace:**
  * Poslouchá `MSG_BEACON` z okolních buněk, vyhodnocuje jejich `0xRRXXXXXX` (včetně toho, zda jde o běžnou buňku nebo ostrovní režim).
  * Registruje se / hlásí svou přítomnost a posílá/přijímá uživatelská či telemetrická data.
  * Striktně dodržuje **LBT / RX-first**, **10% ToA** a **deduplikaci**.
  * Nepůsobí jako mesh repeater pro cizí uzly.
* **Lokální správa na 2,4 GHz (BT / Wi-Fi AP):**
  * Ve výchozím stavu je 2,4 GHz BT/Wi-Fi AP vypnuté (úspora energie a čisté rádiové prostředí).
  * Zapíná se cíleně (např. tlačítkem, lokálním podnětem nebo řídicím příkazem) a po uplynutí nastaveného timeoutu nebo ukončení sezení se automaticky vypne.

### 4.3 Klíčové moduly `fw-client`
* `lora_sx1262` – společný ovladač s LBT / RX-first a 10% ToA hlídačem.
* `client_link` – skenování beaconů, výběr buňky, registrace, odesílání/příjem rámců a zpracování ostrovního stavu buňky.
* `local_mgmt_2g4` – řízené zapínání/vypínání BT nebo Wi-Fi AP pro servis a konfiguraci + časovač automatického vypnutí.
* `proto_codec` – společná práce s `0xRRXXXXXX` a zprávami protokolu.

---

## 5. Doporučený postup realizace a testování
1. **Fáze 1 – Společný protokol a rádiové základy:** `proto_codec`, `0xRRXXXXXX`, `MSG_BEACON`, LBT/RX-first a 10% ToA počítadlo.
2. **Fáze 2 – `fw-cell` jádro:** Autodetekce W5500, stavový automat přepínání 4 režimů s hysterezí, *heartbeat* dohled a `reachability_table`.
3. **Fáze 3 – `fw-client`:** 868 MHz provoz vůči buňce + bezpečné zapínání/vypínání 2,4 GHz BT / Wi-Fi AP.
4. **Fáze 4 – Scénáře výpadků a zátěžové testy:** Výpadek IP/W5500, ztráta *heartbeat*, přepnutí na ESP-NOW LR (včetně kontroly limitu 4 skoků), přechod do 868 MHz repeateru přes sousední buňku, pád do ostrovního režimu (`0xFFFFFFFE` / stav `R_hi`) a ověření, že lokální provoz v buňce běží dál bez porušení 10% ToA.

---

## 6. Doplnění (dodatečně zadané)

### 6.1 Webová aplikace v klientovi
V ní bude možné vše potřebné nastavit a přímo komunikovat: chaty, sdílení, mini web, RSS, sledování stavu sítě.

### 6.2 Šifrování
Šifrovaná komunikace mezi PtP uzly a mezi klientem a serverem (službou). Šifrovaný je pouze payload; hlavička zůstává čitelná pro směrování.

### 6.3 Server (služba)
* Platforma: Oracle Cloud Always Free, instance VM.Standard.E2.1.Micro (AMD, x86_64, 1 GB RAM).
* Původní varianta na Orange Pi Zero (256 MB RAM, boot z USB HDD 250 GB) je **zrušena**.
* Výstupem mají být binárky základních služeb potřebné pro síť ShadowNet2k_LoRa; nasazení na server bude provedeno později, po otestování.

### 6.4 Toolchain
Firmware se sestavuje nativně v **ESP-IDF, minimálně verze 5.5.6** (PlatformIO/Arduino varianta je opuštěna).

### 6.5 Odkazy
* Protokol a formát rámců: `docs/PROTOCOL.md`
* Postup vývoje a testování: `docs/PROCESS.md`
