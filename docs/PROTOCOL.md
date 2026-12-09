# Komunikační protokol ShadowNet2k

Tento dokument popisuje formát, který je implementován v `lib/proto_codec` a `lib/mesh_core`.
Zadání je v `docs/ZADANI.md`; pokud se rozcházejí, platí zadání a kód se opraví.

## 1. Adresa `0xRRXXXXXX`

| Bity | Pole | Význam |
|---|---|---|
| 31..28 | `R_hi` | stav buňky (`CellStatus`) |
| 27..24 | `R_lo` | `geoID` – globální zóna (0–15) |
| 23..16 | sektor (`XX0000`) | 256 hlavních sektorů v rámci geoID |
| 15..8 | podsektor (`00xx00`) | 256 podsektorů |
| 7..0 | buňka (`0000FF`) | 256 lokálních buněk v podsektoru |

Hodnoty `R_hi` (`CellStatus`): `0x0` UNKNOWN, `0x1` IP_VPN (přímý uplink), `0x2`–`0x5` ESP-NOW LR s 1–4 skoky,
`0x6` LORA_REPEATER, `0x7` ISLAND, `0x8` CONGESTED (vyčerpaný ToA / plné fronty), `0x9` MAINTENANCE, `0xF` vyhrazeno.

Rezervované hodnoty:

| Konstanta | Hodnota | Použití |
|---|---|---|
| `ADDR_BROADCAST` | `0xFFFFFFFF` | všesměrový / globální cíl |
| `ADDR_ISLAND_BEACON` | `0xFFFFFFFE` | uplink pole v `MSG_BEACON` buňky bez cesty do sítě |
| `ADDR_UNASSIGNED` | `0x00000000` | neurčeno |
| `SITE_LOCAL` | `site_id == 0x000000` | lokální provoz uvnitř buňky, nikdy do páteře |

Všechny extrakce jsou v `proto_codec.h`: `get_status`, `get_geo_id`, `get_site_id`, `get_sector`, `get_subsector`,
`get_cell_leaf`, `make_addr`, `make_addr_site`, `with_status`, `route_key`, `hierarchy_match`.

## 2. Rámec

Rámec na drátě: **hlavička 28 B + payload (0–200 B) + CRC-16/CCITT (2 B)**. Maximum 230 B.

| Offset | Velikost | Pole |
|---|---|---|
| 0 | 1 | magic `0x5B` |
| 1 | 1 | verze `1` |
| 2 | 1 | `type` (`MsgType`) |
| 3 | 1 | `flags` (`FrameFlags`) |
| 4 | 1 | `hop_count` (přepisuje se při přeposlání) |
| 5 | 1 | `hop_limit` (výchozí 6) |
| 6–9 | 4 | `src_addr` – adresa zdrojové buňky (LE) |
| 10–13 | 4 | `dst_addr` – adresa cílové buňky / broadcast |
| 14–17 | 4 | `src_node` – 32bitové ID uzlu (spodní 4 B MAC) |
| 18–21 | 4 | `dst_node` – cílový uzel (0 = buňka samotná / všichni) |
| 22–25 | 4 | `via_node` – další linkový skok (0 = žádný) |
| 26–27 | 2 | `msg_id` – pořadové číslo uzlu, slouží k deduplikaci |
| 28… | 0–200 | payload |
| konec−2 | 2 | CRC-16/CCITT (poly 0x1021, init 0xFFFF) přes vše předchozí |

Délka payloadu se **nepřenáší** – odvodí se z délky rámce (`len − 28 − 2`), což šetří bajt ToA.

### Typy zpráv (`MsgType`)

| Hodnota | Název | Účel |
|---|---|---|
| 0x01 | `MSG_BEACON` | periodické ohlášení buňky (viz §3) |
| 0x02 | `MSG_JOIN` | klient → buňka: registrace |
| 0x03 | `MSG_JOIN_ACK` | buňka → klient: potvrzení registrace |
| 0x04 | `MSG_DATA` | uživatelská / telemetrická data |
| 0x05 | `MSG_ACK` | potvrzení přijetí |
| 0x06 | `MSG_HEARTBEAT` | dohled uplinku (viz §4) |
| 0x07 | `MSG_ROUTE_ADV` | ohlášení dosažitelných `site_id` (páteř) |
| 0x08 | `MSG_LEAVE` | odhlášení |

### Příznaky (`FrameFlags`)

| Bit | Název | Význam |
|---|---|---|
| 0x01 | `FF_ACK_REQ` | žádost o potvrzení |
| 0x02 | `FF_LOCAL` | jen lokální provoz v buňce, nikdy do páteře |
| 0x04 | `FF_PRIORITY` | nouzová priorita – smí využít 10% rezervu ToA |
| 0x08 | `FF_FROM_CLIENT` | rámec pochází od klienta |
| 0x10 | `FF_ENCRYPTED` | payload je `ciphertext ‖ tag16` (ChaCha20-Poly1305) |

### Šifrování payloadu

- Hlavička **není šifrovaná** (je potřeba pro směrování); je vázaná jako AAD. Změna `src/dst`, `msg_id`, `type`, `flags` nebo `hop_limit` rámec odmítne.
- `hop_count` z AAD vyjmut, protože ho přeposílání mění.
- Nonce 12 B = `src_node (4) ‖ msg_id (2) ‖ 0 (6)`; unikátní, dokud se `(src_node, msg_id)` nepoužije dvakrát pod stejným klíčem.
- Klíč relace: HKDF-SHA256(salt = nonce, ikm = X25519 sdílené tajemství, info = `"shadownet/payload/v1|<label>"`). Label `ptp` nebo `client-server`.
- Při šifrování se payload zvětší o 16 B tagu; maximum čistého payloadu je tedy 184 B.

## 3. `MSG_BEACON` (payload 12 B, LE)

| Offset | Velikost | Pole |
|---|---|---|
| 0 | 4 | `cell_addr` – vlastní `0xRRXXXXXX` buňky (R_hi = aktuální stav) |
| 4 | 4 | `uplink_addr` – přes koho jde uplink; `0xFFFFFFFE` = ostrov |
| 8 | 1 | `uplink_hops` – skoky k IP páteři (0 = IP brána, 0xFF = bez cesty) |
| 9 | 1 | `toa_used_pct` – využití ToA rozpočtu 0–100 % |
| 10 | 1 | `clients` – počet registrovaných klientů |
| 11 | 1 | `beacon_interval_s` |

Klient ohodnotí beacony (`CellSelector::score`): RSSI, záporné SNR, bonus za uplink, penalizace za vytížení ToA.
Přepnutí buňky jen při zlepšení o hysterezi (výchozí 6 dB).

## 4. `MSG_HEARTBEAT` (payload 13 B, LE)

| Offset | Velikost | Pole |
|---|---|---|
| 0 | 4 | `cell_addr` |
| 4 | 1 | `hops_to_ip` (0 = IP brána, 0xFF = bez cesty) |
| 5 | 4 | `seq` |
| 9 | 4 | `parent_node` – přes koho odesílatel jde (split horizon proti smyčkám) |

Strop páteře bez IP: **nejvýše 4 skoky** (`kMaxEspNowHopsNoIp`). Buňka s 4 skoky už nesmí být rodičem.

## 5. Pravidla éteru

- **LBT / CAD před každým TX** (`TxPolicy`): nejdřív kontrola ToA, pak CAD s opakováním, teprve pak TX. Při obsazení se rámec neodešle (`DEFERRED_BUSY`).
- **10 % ToA** v klouzavém hodinovém okně (`ToaBudget`, 60 kroků po minutě). ToA se účtuje až po úspěšném odeslání.
- **Rezerva 10 %** jen pro `FF_PRIORITY`.
- **Deduplikace** `(src_node, msg_id)` v cache s časovou platností (`DedupCache`, výchozí 300 s).
- **TTL**: rámec se smí přeposlat jen když `hop_count + 1 ≤ hop_limit` (`can_forward`).
- **Směrování** (`ReachabilityTable::route`): lokální cíl → doručit; přímý soused → přes něj; soused blíž k cíli
  v hierarchii (`hierarchy_match`) → přes něj; jinak uplink, pokud existuje; ostrov → zahodit (nevysílat globálně).

## 6. Tabulka dosažitelnosti

`ReachabilityTable`: `node_id → (mac, addr, iface, RSSI, SNR, hops_to_ip, last_seen)`, TTL výchozí 120 s, max 32 sousedů.
Naučené trasy (`learn_route`): `route_key(cíl) → via_node`, max 64 položek.

## 7. Režimy buňky (`CellFsm`)

Priorita: `IP_VPN` > `ESP-NOW LR` (≤ 4 skoky) > `LORA_REPEATER` > `ISLAND`.
Přechody s hysterezí (výchozí hodnoty v `FsmConfig`):

| Parametr | Výchozí | Význam |
|---|---|---|
| `boot_grace_ms` | 8 s | RX-first po startu, dokud se nerozhoduje |
| `ip_hb_timeout_ms` | 15 s | bez heartbeatu páteře → IP nedostupné |
| `lr_hb_timeout_ms` | 10 s | bez heartbeatu ESP-NOW rodiče |
| `lora_beacon_timeout_ms` | 180 s | bez beaconu sousední buňky s uplinkem |
| `hold_down_ms` | 3 s | tolerance krátkého výpadku aktuálního režimu |
| `hold_up_ms` | 10 s | lepší režim musí být stabilní tak dlouho (anti-flap) |
| `min_dwell_ms` | 5 s | minimální doba v režimu mezi přepnutími |

Režim `ESP-NOW LR` nastaví `R_hi` podle počtu skoků (`ST_ESPNOW_LR_1`…`_4`). Režim `ISLAND` vysílá beacon s `0xFFFFFFFE`.

## 8. Port a rozhraní

- `fw-cell`: SX1262 (SPI, CS/RST/BUSY/DIO1), W5500 (SPI, CS/RST/INT, autodetekce VERSIONR = 0x04), ESP-NOW LR.
- `fw-client`: SX1262; 2,4 GHz rádio jen pro servis (BLE / Wi-Fi AP) a vypne se po 10 min.
- Konkrétní piny: `src/common/board_pins.h` (Arduino verze, bude nahrazena IDF verzí).
