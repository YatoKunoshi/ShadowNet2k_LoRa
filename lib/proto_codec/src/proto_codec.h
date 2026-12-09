// SPDX-License-Identifier: GPL-3.0-or-later
// ShadowNet2k – společný protokol (fw-cell + fw-client)
// Adresa 0xRRXXXXXX, formát rámců, MSG_BEACON. Čistý C++ bez závislosti na Arduinu
// (testuje se nativně na PC, viz test/host).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace sn {

// ---------------------------------------------------------------------------
// 1) Adresa 0xRRXXXXXX
//    31..28 R_hi  – stav buňky (CellStatus)
//    27..24 R_lo  – geoID (globální zóna)
//    23..16       – hlavní sektor (XX)
//    15..8        – podsektor   (xx)
//     7..0        – lokální buňka (FF)
// ---------------------------------------------------------------------------
using addr_t = uint32_t;

enum CellStatus : uint8_t {
  ST_UNKNOWN        = 0x0,  // booting / neznámý stav
  ST_IP_VPN         = 0x1,  // přímý IP/VPN uplink (brána, 0 skoků do páteře)
  ST_ESPNOW_LR_1    = 0x2,  // uplink přes ESP-NOW LR, 1 skok k IP bráně
  ST_ESPNOW_LR_2    = 0x3,  //                         2 skoky
  ST_ESPNOW_LR_3    = 0x4,  //                         3 skoky
  ST_ESPNOW_LR_4    = 0x5,  //                         4 skoky (strop!)
  ST_LORA_REPEATER  = 0x6,  // uplink přes sousední buňku na 868 MHz
  ST_ISLAND         = 0x7,  // ostrov – bez cesty do globální sítě
  ST_CONGESTED      = 0x8,  // vyčerpaný ToA rozpočet / plné fronty (dočasné)
  ST_MAINTENANCE    = 0x9,  // servisní režim
  // 0xA..0xE rezerva
  ST_RESERVED_F     = 0xF   // vyhrazeno pro speciální adresy (0xFFFFFFFx)
};

constexpr uint8_t kMaxEspNowHopsNoIp = 4;     // tvrdý strop páteře bez IP

// Rezervované / speciální hodnoty
constexpr addr_t ADDR_BROADCAST     = 0xFFFFFFFFu; // globální / všesměrový cíl
constexpr addr_t ADDR_ISLAND_BEACON = 0xFFFFFFFEu; // MSG_BEACON: buňka bez cesty do sítě
constexpr addr_t ADDR_UNASSIGNED    = 0x00000000u;
constexpr uint32_t SITE_LOCAL       = 0x000000u;   // site_id == 0 → "moje buňka" (lokální provoz)
constexpr uint32_t SITE_MASK        = 0x00FFFFFFu;

constexpr uint8_t  get_status(addr_t a)      { return uint8_t((a >> 28) & 0x0F); }
constexpr uint8_t  get_geo_id(addr_t a)      { return uint8_t((a >> 24) & 0x0F); }
constexpr uint32_t get_site_id(addr_t a)     { return a & SITE_MASK; }
constexpr uint8_t  get_sector(addr_t a)      { return uint8_t((a >> 16) & 0xFF); }
constexpr uint8_t  get_subsector(addr_t a)   { return uint8_t((a >> 8) & 0xFF); }
constexpr uint8_t  get_cell_leaf(addr_t a)   { return uint8_t(a & 0xFF); }

constexpr addr_t make_addr(uint8_t status, uint8_t geo, uint8_t sector, uint8_t subsector, uint8_t leaf) {
  return (addr_t(status & 0x0F) << 28) | (addr_t(geo & 0x0F) << 24) |
         (addr_t(sector) << 16) | (addr_t(subsector) << 8) | addr_t(leaf);
}
constexpr addr_t make_addr_site(uint8_t status, uint8_t geo, uint32_t site) {
  return (addr_t(status & 0x0F) << 28) | (addr_t(geo & 0x0F) << 24) | (site & SITE_MASK);
}
constexpr addr_t with_status(addr_t a, uint8_t status) {
  return (a & 0x0FFFFFFFu) | (addr_t(status & 0x0F) << 28);
}
// Směrovací identita = geoID + site_id (stav R_hi se pro směrování ignoruje).
constexpr uint32_t route_key(addr_t a)       { return a & 0x0FFFFFFFu; }
constexpr bool is_special(addr_t a)          { return (a & 0xFFFFFFF0u) == 0xFFFFFFF0u; }
constexpr bool is_broadcast(addr_t a)        { return a == ADDR_BROADCAST; }
constexpr bool is_local_site(addr_t a)       { return !is_special(a) && get_site_id(a) == SITE_LOCAL; }
constexpr bool status_has_uplink(uint8_t s)  { return s >= ST_IP_VPN && s <= ST_LORA_REPEATER; }
constexpr bool status_is_espnow(uint8_t s)   { return s >= ST_ESPNOW_LR_1 && s <= ST_ESPNOW_LR_4; }
constexpr uint8_t espnow_status_for_hops(uint8_t hops) {   // hops 1..4
  return (hops >= 1 && hops <= kMaxEspNowHopsNoIp) ? uint8_t(ST_ESPNOW_LR_1 + hops - 1) : uint8_t(ST_ISLAND);
}
// Úroveň shody v hierarchii (0 = jiný geoID, 1 = stejný geoID, 2 = sektor, 3 = podsektor, 4 = stejná buňka)
uint8_t hierarchy_match(addr_t a, addr_t b);
const char* status_name(uint8_t s);
// "0x1C0A0B0C" → buf (min. 11 B)
void addr_to_str(addr_t a, char* buf, size_t len);

// ---------------------------------------------------------------------------
// 2) Rámec
// ---------------------------------------------------------------------------
enum MsgType : uint8_t {
  MSG_BEACON     = 0x01,  // periodické ohlášení buňky (stav, uplink, zátěž)
  MSG_JOIN       = 0x02,  // klient/buňka → buňka: registrace
  MSG_JOIN_ACK   = 0x03,
  MSG_DATA       = 0x04,  // uživatelská / telemetrická data
  MSG_ACK        = 0x05,
  MSG_HEARTBEAT  = 0x06,  // dohled uplinku (ESP-NOW LR / IP páteř)
  MSG_ROUTE_ADV  = 0x07,  // ohlášení dosažitelných site_id (páteř)
  MSG_LEAVE      = 0x08,
};

enum FrameFlags : uint8_t {
  FF_ACK_REQ   = 0x01,   // žádost o potvrzení
  FF_LOCAL     = 0x02,   // pouze lokální provoz v buňce, nikdy nepředávat do páteře
  FF_PRIORITY  = 0x04,   // nouzová priorita (viz ToA rezerva)
  FF_FROM_CLIENT = 0x08,
};

constexpr uint8_t kProtoMagic   = 0x5B;   // 'S'hadowNet
constexpr uint8_t kProtoVersion = 1;
constexpr uint8_t kDefaultHopLimit = 6;   // celkový strop skoků rámce (všechna média)
constexpr size_t  kHeaderLen    = 28;
constexpr size_t  kCrcLen       = 2;
constexpr size_t  kMaxPayload   = 200;    // SX1262 max 255 B celkem
constexpr size_t  kMaxFrame     = kHeaderLen + kMaxPayload + kCrcLen;

struct FrameHeader {
  uint8_t  type;          // MsgType
  uint8_t  flags;         // FrameFlags
  uint8_t  hop_count;     // kolikrát už byl rámec přeposlán
  uint8_t  hop_limit;     // TTL v počtu skoků
  addr_t   src_addr;      // 0xRRXXXXXX zdrojové buňky
  addr_t   dst_addr;      // 0xRRXXXXXX cílové buňky / ADDR_BROADCAST
  uint32_t src_node;      // unikátní ID uzlu (spodní 4 B MAC)
  uint32_t dst_node;      // cílový uzel v cílové buňce (0 = všichni / buňka samotná)
  uint32_t via_node;      // linkový další skok (0 = žádný / lokální doručení v buňce)
  uint16_t msg_id;        // pořadové číslo zprávy daného uzlu → deduplikace
  uint8_t  payload_len;
};

struct Frame {
  FrameHeader h{};
  uint8_t payload[kMaxPayload]{};
};

// Výsledky dekódování
enum DecodeResult : uint8_t { DEC_OK = 0, DEC_SHORT, DEC_MAGIC, DEC_VERSION, DEC_LEN, DEC_CRC };

uint16_t crc16_ccitt(const uint8_t* data, size_t len, uint16_t crc = 0xFFFF);
// Vrací délku zakódovaného rámce, nebo 0 při chybě.
size_t encode_frame(const Frame& f, uint8_t* out, size_t out_len);
DecodeResult decode_frame(const uint8_t* in, size_t len, Frame& f);
// Předávací kontrola TTL: vrací false, pokud už rámec nesmí být přeposlán.
inline bool can_forward(const FrameHeader& h) { return uint8_t(h.hop_count + 1) <= h.hop_limit && h.hop_count < 0xFF; }

// ---------------------------------------------------------------------------
// 3) MSG_BEACON payload
// ---------------------------------------------------------------------------
struct BeaconPayload {
  addr_t   cell_addr;     // vlastní adresa buňky 0xRRXXXXXX (R_hi = aktuální stav)
  addr_t   uplink_addr;   // přes koho jde uplink; ADDR_ISLAND_BEACON = ostrov
  uint8_t  uplink_hops;   // skoky k IP páteři (0 = sám je IP/VPN brána, 0xFF = žádná cesta)
  uint8_t  toa_used_pct;  // využití ToA rozpočtu 0..100
  uint8_t  clients;       // počet registrovaných klientů
  uint8_t  beacon_interval_s;
};
constexpr size_t kBeaconLen = 4 + 4 + 4;
size_t   encode_beacon(const BeaconPayload& b, uint8_t* out, size_t len);
bool     decode_beacon(const uint8_t* in, size_t len, BeaconPayload& b);
inline bool beacon_is_island(const BeaconPayload& b) {
  return b.uplink_addr == ADDR_ISLAND_BEACON || get_status(b.cell_addr) == ST_ISLAND;
}

// MSG_HEARTBEAT payload (ESP-NOW LR / IP): kolik skoků má odesílatel k IP páteři
struct HeartbeatPayload {
  addr_t  cell_addr;
  uint8_t hops_to_ip;     // 0 = IP brána; 0xFF = bez cesty
  uint32_t seq;
  uint32_t parent_node;   // přes koho jde odesílatel (split horizon proti smyčkám)
};
constexpr size_t kHeartbeatLen = 13;
size_t encode_heartbeat(const HeartbeatPayload& p, uint8_t* out, size_t len);
bool   decode_heartbeat(const uint8_t* in, size_t len, HeartbeatPayload& p);

// Little helpers (LE)
inline void put_u16(uint8_t* p, uint16_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
inline void put_u32(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; ++i) p[i] = uint8_t(v >> (8 * i)); }
inline uint16_t get_u16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
inline uint32_t get_u32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }

}  // namespace sn
