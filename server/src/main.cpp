// SPDX-License-Identifier: GPL-3.0-or-later
// Služba ShadowNet2k: přijímá šifrované rámce přes UDP, vede stav sítě,
// a vystavuje ho přes HTTP (GET /status). Jedno vlákno, poll().
//
// Použití:
//   SN_PAYLOAD_KEY=<64 hex> sn_server [--bind 127.0.0.1] [--udp 7700] [--http 8080]
// Klíč se předává jen přes prostředí, ne přes argumenty (kvůli `ps`).
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <string>
#include "http_status.h"
#include "ingest.h"
#include "web.h"

using namespace sn;
using namespace sn::server;

static int bind_socket(int type, const char* addr, uint16_t port) {
  int fd = socket(AF_INET, type, 0);
  if (fd < 0) return -1;
  int one = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in sa{};
  sa.sin_family = AF_INET;
  sa.sin_port = htons(port);
  if (inet_pton(AF_INET, addr, &sa.sin_addr) != 1) { close(fd); return -1; }
  if (bind(fd, reinterpret_cast<sockaddr*>(&sa), sizeof sa) < 0) { close(fd); return -1; }
  return fd;
}

static uint32_t now_s() {
  return uint32_t(time(nullptr));
}

// Obsluha jednoho HTTP spojení: přečte první řádek, odpoví, zavře.
static void serve_http(int cfd, Ingest& ingest) {
  timeval tv{1, 0};  // max 1 s čekání na klienta; nezdržuje příjem UDP déle
  setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  setsockopt(cfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
  char buf[1024];
  ssize_t n = recv(cfd, buf, sizeof buf - 1, 0);
  std::string line;
  if (n > 0) {
    buf[n] = 0;
    const char* eol = strstr(buf, "\r\n");
    if (!eol) eol = strchr(buf, '\n');
    line.assign(buf, eol ? size_t(eol - buf) : size_t(n));
  }
  const uint32_t t = now_s();
  const Site site{ingest.status_json(t), rss_feed(ingest.feed(), t), status_html(ingest, t)};
  const std::string body = http_response(line, site);
  size_t off = 0;
  while (off < body.size()) {
    ssize_t w = send(cfd, body.data() + off, body.size() - off, MSG_NOSIGNAL);
    if (w <= 0) break;
    off += size_t(w);
  }
  close(cfd);
}

int main(int argc, char** argv) {
  const char* bind_addr = "127.0.0.1";
  uint16_t udp_port = 7700, http_port = 8080;
  for (int i = 1; i < argc; ++i) {
    if (!strcmp(argv[i], "--bind") && i + 1 < argc) bind_addr = argv[++i];
    else if (!strcmp(argv[i], "--udp") && i + 1 < argc) udp_port = uint16_t(atoi(argv[++i]));
    else if (!strcmp(argv[i], "--http") && i + 1 < argc) http_port = uint16_t(atoi(argv[++i]));
    else { fprintf(stderr, "usage: SN_PAYLOAD_KEY=<hex64> sn_server [--bind A] [--udp P] [--http P]\n"); return 2; }
  }

  uint8_t key[32];
  if (!parse_hex_key(getenv("SN_PAYLOAD_KEY"), key)) {
    fprintf(stderr, "SN_PAYLOAD_KEY must be 64 hex characters\n");
    return 2;
  }

  int ufd = bind_socket(SOCK_DGRAM, bind_addr, udp_port);
  int hfd = bind_socket(SOCK_STREAM, bind_addr, http_port);
  if (ufd < 0 || hfd < 0) {
    perror("bind");
    return 1;
  }
  if (listen(hfd, 8) < 0) { perror("listen"); return 1; }
  fprintf(stderr, "sn_server: udp %s:%u, http %s:%u\n", bind_addr, udp_port, bind_addr, http_port);

  Ingest ingest(key);
  uint8_t frame[1024];
  pollfd fds[2] = {{ufd, POLLIN, 0}, {hfd, POLLIN, 0}};
  for (;;) {
    if (poll(fds, 2, -1) < 0) {
      if (errno == EINTR) continue;
      perror("poll");
      return 1;
    }
    if (fds[0].revents & POLLIN) {
      ssize_t n = recv(ufd, frame, sizeof frame, 0);
      if (n > 0) ingest.handle(frame, size_t(n), now_s());
    }
    if (fds[1].revents & POLLIN) {
      int cfd = accept(hfd, nullptr, nullptr);
      if (cfd >= 0) serve_http(cfd, ingest);
    }
  }
}
