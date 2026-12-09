// SPDX-License-Identifier: GPL-3.0-or-later
// Zpracování přijatých rámců na serveru: CRC → dedup → (dešifrování) → stav sítě.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <map>
#include <string>
#include <string>
#include <vector>
#include "dedup_cache.h"
#include "proto_codec.h"

namespace sn {
namespace server {

// Stav jedné buňky, odvozený z jejích MSG_BEACON (a heartbeatů).
struct CellRecord {
  addr_t   addr = 0;          // poslední známá 0xRRXXXXXX
  uint8_t  status = 0;        // R_hi
  uint8_t  hops_to_ip = 0xFF;
  uint8_t  toa_pct = 0;
  uint8_t  clients = 0;
  uint32_t last_seen_s = 0;   // čas posledního přijetí (s, serverový)
  uint32_t frames = 0;
};

enum class Verdict : uint8_t {
  ACCEPTED = 0,
  BAD_FRAME,       // špatná magie/verze/CRC/délka
  DUPLICATE,       // (src_node, msg_id) už viděno
  BAD_AUTH,        // šifrovaný payload se nepodařilo ověřit (chybný klíč / změna)
  UNSUPPORTED,     // typ zprávy, který server nezpracovává
};

// Klíč pro payload ve směru buňka → služba (jeden sdílený klíč v této verzi;
// per-zařízení klíče přijdou s handshakem #8).
struct IngestResult {
  Verdict verdict;
  MsgType type;
  uint32_t src_node;
};

class Ingest {
 public:
  explicit Ingest(const uint8_t key[32], uint32_t dedup_hold_s = 300);
  // Zpracuje jeden přijatý UDP datagram. now_s = serverový čas v sekundách.
  IngestResult handle(const uint8_t* data, size_t len, uint32_t now_s);

  const std::map<addr_t, CellRecord>& cells() const { return cells_; }
  // Stav jako JSON (ručně, bez závislostí).
  std::string status_json(uint32_t now_s) const;
  uint32_t accepted() const { return accepted_; }
  uint32_t rejected() const { return rejected_; }

 private:
  uint8_t key_[32];
  DedupCache<256> dedup_;
  std::map<addr_t, CellRecord> cells_;
  uint32_t accepted_ = 0, rejected_ = 0;
};

}  // namespace server
}  // namespace sn

namespace sn {
namespace server {
// Převede 64 hex znaků (32 B klíč). Vrací false při špatné délce nebo znaku.
bool parse_hex_key(const char* hex, uint8_t out[32]);
}  // namespace server
}  // namespace sn
