// SPDX-License-Identifier: GPL-3.0-or-later
#include "ingest.h"
#include <stdio.h>
#include <string.h>
#include "secure_payload.h"

namespace sn {
namespace server {

Ingest::Ingest(const uint8_t key[32], uint32_t dedup_hold_s)
    : dedup_(dedup_hold_s * 1000UL) {
  memcpy(key_, key, 32);
}

IngestResult Ingest::handle(const uint8_t* data, size_t len, uint32_t now_s) {
  Frame f;
  if (decode_frame(data, len, f) != DEC_OK) {
    ++rejected_;
    return {Verdict::BAD_FRAME, MSG_BEACON, 0};
  }
  const IngestResult base_hdr{Verdict::ACCEPTED, MsgType(f.h.type), f.h.src_node};
  if (dedup_.seen_or_insert(f.h.src_node, f.h.msg_id, now_s * 1000UL)) {
    ++rejected_;
    return {Verdict::DUPLICATE, base_hdr.type, base_hdr.src_node};
  }
  if (f.h.flags & FF_ENCRYPTED) {
    if (!open_frame(key_, f)) {
      ++rejected_;
      return {Verdict::BAD_AUTH, base_hdr.type, base_hdr.src_node};
    }
  }
  if (f.h.type == MSG_BEACON) {
    BeaconPayload b;
    if (!decode_beacon(f.payload, f.h.payload_len, b)) {
      ++rejected_;
      return {Verdict::BAD_FRAME, base_hdr.type, base_hdr.src_node};
    }
    CellRecord& c = cells_[b.cell_addr];
    c.addr = b.cell_addr;
    c.status = get_status(b.cell_addr);
    c.hops_to_ip = b.uplink_hops;
    c.toa_pct = b.toa_used_pct;
    c.clients = b.clients;
    c.last_seen_s = now_s;
    ++c.frames;
  } else if (f.h.type == MSG_HEARTBEAT) {
    HeartbeatPayload hb;
    if (!decode_heartbeat(f.payload, f.h.payload_len, hb)) {
      ++rejected_;
      return {Verdict::BAD_FRAME, base_hdr.type, base_hdr.src_node};
    }
    CellRecord& c = cells_[hb.cell_addr];
    c.addr = hb.cell_addr;
    c.status = get_status(hb.cell_addr);
    c.hops_to_ip = hb.hops_to_ip;
    c.last_seen_s = now_s;
    c.parent_node = hb.parent_node;
    c.hb_seq = hb.seq;
    ++c.heartbeats;
    ++c.frames;
  } else if (f.h.type == MSG_DATA) {
    feed_.push_back(FeedItem{
        std::string(reinterpret_cast<const char*>(f.payload), f.h.payload_len), now_s, f.h.src_node});
    if (feed_.size() > kFeedMax) feed_.pop_front();
  } else {
    ++rejected_;
    return {Verdict::UNSUPPORTED, base_hdr.type, base_hdr.src_node};
  }
  ++accepted_;
  return base_hdr;
}

std::string Ingest::status_json(uint32_t now_s) const {
  std::string out = "{\"accepted\":" + std::to_string(accepted_) +
                    ",\"rejected\":" + std::to_string(rejected_) + ",\"cells\":[";
  bool first = true;
  for (const auto& kv : cells_) {
    const CellRecord& c = kv.second;
    char buf[256];
    snprintf(buf, sizeof buf,
             "%s{\"addr\":\"0x%08X\",\"status\":\"%s\",\"hops_to_ip\":%u,\"toa_pct\":%u,"
             "\"clients\":%u,\"age_s\":%u,\"frames\":%u,\"heartbeats\":%u}",
             first ? "" : ",", unsigned(c.addr), status_name(c.status),
             unsigned(c.hops_to_ip), unsigned(c.toa_pct), unsigned(c.clients),
             unsigned(now_s - c.last_seen_s), unsigned(c.frames), unsigned(c.heartbeats));
    out += buf;
    first = false;
  }
  out += "]}";
  return out;
}

bool parse_hex_key(const char* hex, uint8_t out[32]) {
  if (!hex) return false;
  if (strlen(hex) != 64) return false;
  for (size_t i = 0; i < 32; ++i) {
    int v = 0;
    for (int k = 0; k < 2; ++k) {
      char c = hex[2 * i + k];
      int d;
      if (c >= '0' && c <= '9') d = c - '0';
      else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
      else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
      else return false;
      v = (v << 4) | d;
    }
    out[i] = uint8_t(v);
  }
  return true;
}

}  // namespace server
}  // namespace sn
