// SPDX-License-Identifier: GPL-3.0-or-later
// Mock buňka pro integrační test: pošle beacon, heartbeat a šifrovanou zprávu
// přes UDP na sn_server. Použití: mock_cell <klíč-hex-64> <udp-port> <text>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "ingest.h"
#include "proto_codec.h"
#include "secure_payload.h"

using namespace sn;
using namespace sn::server;

static bool send_frame(int fd, const sockaddr_in& to, Frame& f, uint8_t* buf) {
  const size_t n = encode_frame(f, buf, kMaxFrame);
  return n > 0 && sendto(fd, buf, n, 0, reinterpret_cast<const sockaddr*>(&to), sizeof to) == ssize_t(n);
}

int main(int argc, char** argv) {
  if (argc != 4) {
    fprintf(stderr, "usage: mock_cell <key-hex64> <udp-port> <text>\n");
    return 2;
  }
  uint8_t key[32];
  if (!parse_hex_key(argv[1], key)) {
    fprintf(stderr, "bad key\n");
    return 2;
  }
  const uint16_t port = uint16_t(atoi(argv[2]));
  const char* text = argv[3];
  const size_t tlen = strlen(text);
  if (tlen > kMaxPayload) return 2;

  const uint32_t cell_node = 0xC1;
  const addr_t cell = make_addr(ST_IP_VPN, 1, 2, 3, 4);

  int fd = socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(port);
  inet_pton(AF_INET, "127.0.0.1", &to.sin_addr);
  uint8_t buf[kMaxFrame];

  // 1) beacon
  Frame b{};
  BeaconPayload bp{cell, ADDR_BROADCAST, 0, 12, 1, 5};
  b.h = {MSG_BEACON, 0, 0, 6, cell, ADDR_BROADCAST, cell_node, 0, 0, 1, kBeaconLen};
  encode_beacon(bp, b.payload, sizeof b.payload);
  if (!send_frame(fd, to, b, buf)) return 1;

  // 2) heartbeat
  Frame h{};
  HeartbeatPayload hp{cell, 0, 5, cell_node};
  h.h = {MSG_HEARTBEAT, 0, 0, 6, cell, ADDR_BROADCAST, cell_node, 0, 0, 2, kHeartbeatLen};
  encode_heartbeat(hp, h.payload, sizeof h.payload);
  if (!send_frame(fd, to, h, buf)) return 1;

  // 3) šifrovaná zpráva (hlavička čitelná, payload zašifrovaný)
  Frame d{};
  d.h = {MSG_DATA, 0, 0, 6, cell, make_addr(0, 1, 2, 3, 4), cell_node, 0, 0, 3, uint8_t(tlen)};
  memcpy(d.payload, text, tlen);
  if (!seal_frame(key, d)) return 1;
  if (!send_frame(fd, to, d, buf)) return 1;

  close(fd);
  return 0;
}
