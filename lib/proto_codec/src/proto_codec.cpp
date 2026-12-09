// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto_codec.h"
#include <stdio.h>
#include <string.h>

namespace sn {

uint8_t hierarchy_match(addr_t a, addr_t b) {
  if (get_geo_id(a) != get_geo_id(b)) return 0;
  if (get_sector(a) != get_sector(b)) return 1;
  if (get_subsector(a) != get_subsector(b)) return 2;
  if (get_cell_leaf(a) != get_cell_leaf(b)) return 3;
  return 4;
}

const char* status_name(uint8_t s) {
  switch (s) {
    case ST_UNKNOWN: return "UNKNOWN";
    case ST_IP_VPN: return "IP_VPN";
    case ST_ESPNOW_LR_1: return "ESPNOW_LR/1";
    case ST_ESPNOW_LR_2: return "ESPNOW_LR/2";
    case ST_ESPNOW_LR_3: return "ESPNOW_LR/3";
    case ST_ESPNOW_LR_4: return "ESPNOW_LR/4";
    case ST_LORA_REPEATER: return "LORA_REPEATER";
    case ST_ISLAND: return "ISLAND";
    case ST_CONGESTED: return "CONGESTED";
    case ST_MAINTENANCE: return "MAINTENANCE";
    default: return "RESERVED";
  }
}

void addr_to_str(addr_t a, char* buf, size_t len) { snprintf(buf, len, "0x%08lX", (unsigned long)a); }

uint16_t crc16_ccitt(const uint8_t* d, size_t n, uint16_t crc) {
  while (n--) {
    crc ^= uint16_t(*d++) << 8;
    for (int i = 0; i < 8; ++i) crc = (crc & 0x8000) ? uint16_t((crc << 1) ^ 0x1021) : uint16_t(crc << 1);
  }
  return crc;
}

// Rozložení hlavičky (28 B, LE):
// [0] magic, [1] version, [2] type, [3] flags, [4] hop_count, [5] hop_limit,
// [6..9] src_addr, [10..13] dst_addr, [14..17] src_node, [18..21] dst_node, [22..25] via_node,
// [26..27] msg_id, [28..] payload, CRC16
// payload_len se nepřenáší zvlášť – je to (len - header - crc). Ušetří bajt ToA.
size_t encode_frame(const Frame& f, uint8_t* out, size_t out_len) {
  const size_t n = kHeaderLen + f.h.payload_len + kCrcLen;
  if (f.h.payload_len > kMaxPayload || out_len < n) return 0;
  out[0] = kProtoMagic; out[1] = kProtoVersion; out[2] = f.h.type; out[3] = f.h.flags;
  out[4] = f.h.hop_count; out[5] = f.h.hop_limit;
  put_u32(out + 6, f.h.src_addr); put_u32(out + 10, f.h.dst_addr);
  put_u32(out + 14, f.h.src_node); put_u32(out + 18, f.h.dst_node);
  put_u32(out + 22, f.h.via_node); put_u16(out + 26, f.h.msg_id);
  memcpy(out + kHeaderLen, f.payload, f.h.payload_len);
  put_u16(out + kHeaderLen + f.h.payload_len, crc16_ccitt(out, kHeaderLen + f.h.payload_len));
  return n;
}

DecodeResult decode_frame(const uint8_t* in, size_t len, Frame& f) {
  if (len < kHeaderLen + kCrcLen) return DEC_SHORT;
  if (in[0] != kProtoMagic) return DEC_MAGIC;
  if (in[1] != kProtoVersion) return DEC_VERSION;
  const size_t pl = len - kHeaderLen - kCrcLen;
  if (pl > kMaxPayload) return DEC_LEN;
  if (crc16_ccitt(in, len - kCrcLen) != get_u16(in + len - kCrcLen)) return DEC_CRC;
  f.h.type = in[2]; f.h.flags = in[3]; f.h.hop_count = in[4]; f.h.hop_limit = in[5];
  f.h.src_addr = get_u32(in + 6); f.h.dst_addr = get_u32(in + 10);
  f.h.src_node = get_u32(in + 14); f.h.dst_node = get_u32(in + 18);
  f.h.via_node = get_u32(in + 22); f.h.msg_id = get_u16(in + 26);
  f.h.payload_len = uint8_t(pl);
  memcpy(f.payload, in + kHeaderLen, pl);
  return DEC_OK;
}

size_t encode_beacon(const BeaconPayload& b, uint8_t* out, size_t len) {
  if (len < kBeaconLen) return 0;
  put_u32(out, b.cell_addr); put_u32(out + 4, b.uplink_addr);
  out[8] = b.uplink_hops; out[9] = b.toa_used_pct; out[10] = b.clients; out[11] = b.beacon_interval_s;
  return kBeaconLen;
}
bool decode_beacon(const uint8_t* in, size_t len, BeaconPayload& b) {
  if (len < kBeaconLen) return false;
  b.cell_addr = get_u32(in); b.uplink_addr = get_u32(in + 4);
  b.uplink_hops = in[8]; b.toa_used_pct = in[9]; b.clients = in[10]; b.beacon_interval_s = in[11];
  return true;
}

size_t encode_heartbeat(const HeartbeatPayload& p, uint8_t* out, size_t len) {
  if (len < kHeartbeatLen) return 0;
  put_u32(out, p.cell_addr); out[4] = p.hops_to_ip; put_u32(out + 5, p.seq); put_u32(out + 9, p.parent_node);
  return kHeartbeatLen;
}
bool decode_heartbeat(const uint8_t* in, size_t len, HeartbeatPayload& p) {
  if (len < kHeartbeatLen) return false;
  p.cell_addr = get_u32(in); p.hops_to_ip = in[4]; p.seq = get_u32(in + 5); p.parent_node = get_u32(in + 9);
  return true;
}

}  // namespace sn
