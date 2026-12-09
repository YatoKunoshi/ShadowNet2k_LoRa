# Postup vývoje (ShadowNet2k)

## 1. Pravidla pro každý úkol
1. Každá část má vlastní **issue** s názvem `[část] popis` a seznamem **akceptačních kritérií** a **testů**.
2. Větev: `feat/<číslo-issue>-<krátký-název>` vytvořená z aktuálního `main`.
3. Commit zprávy v imperativu, odkaz `Refs #<issue>` (`Closes #<issue>` až v PR).
4. PR je vždy nejdřív **draft**; přejde do ready až když projdou všechny kontroly níže.
5. Sloučení (`squash`) je povoleno jen když:
   - prochází CI (`host-tests`, `firmware-build`),
   - jsou splněna akceptační kritéria v issue,
   - nové chování má test (host test nebo zapsaný HW test s výsledkem),
   - není otevřený komentář s blokujícím nálezem.
6. Po sloučení se issue zavře a v PR je uveden výsledek testů.

## 2. Úrovně testování
| Úroveň | Kde | Kdy povinné |
|---|---|---|
| Jednotkové (host) | `test/host`, `make -C test/host` | vždy pro čistou logiku (`lib/*`) |
| Kompilace firmwaru | `pio run -e fw-cell`, `pio run -e fw-client` | vždy pro `src/*` a `lib/hal_*` |
| Integrační (host, simulované rádio) | `test/host` s mock ovladači | pro směrování a FSM |
| Hardwarové (2× XIAO ESP32-S3) | checklist v issue, výsledek v PR | pro každé rádio a každý přechod režimu |
| Zátěžové / ToA | host + 2h simulace, HW měření v terénu | před vydáním |

Hardwarový test se do PR zapíše jako: postup, naměřená hodnota, očekávaná hodnota, PASS/FAIL.

## 3. Bezpečnost (požadavek zadání)
* **Routing hlavička je čitelná** (nutná pro směrování), **šifruje se jen payload**.
* PtP (ESP-NOW a LoRa): AEAD (ChaCha20-Poly1305 nebo AES-GCM z mbedTLS) s klíčem sítě / párovým klíčem; nonce z `src_node` + `msg_id`; ochrana proti opakování přes dedup okno.
* Klient ↔ služba: handshake (X25519) → session klíč → AEAD na payloadu; služba ověřuje identitu zařízení.
* Každý kryptografický kód musí mít test vektorů (RFC 8439) a test odmítnutí upraveného rámce.

## 4. Webová aplikace v klientovi
* Běží lokálně na zařízení přes servisní 2,4 GHz režim (Wi-Fi AP nebo BLE), vypne se timeoutem.
* Funkce: nastavení, chat, sdílení, mini web, RSS, přehled stavu sítě.
* Každá obrazovka má test (E2E s Playwright proti běžícímu emulátoru / buildu).

## 5. Dokumentace
* README se aktualizuje v každém PR, které mění veřejné chování.
* Prezentace (`docs/PREZENTACE.md`) se aktualizuje po každé dokončené fázi.
