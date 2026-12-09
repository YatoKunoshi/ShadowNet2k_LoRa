// SPDX-License-Identifier: GPL-3.0-or-later
#include "http_status.h"

namespace sn {
namespace server {

static std::string reply(int code, const char* reason, const char* ctype, const std::string& body) {
  std::string r = "HTTP/1.1 " + std::to_string(code) + " " + reason + "\r\n";
  r += "Content-Type: " + std::string(ctype) + "\r\n";
  r += "Content-Length: " + std::to_string(body.size()) + "\r\n";
  r += "Connection: close\r\n\r\n";
  r += body;
  return r;
}

std::string http_response(const std::string& request_line, const std::string& status_json) {
  // Rozdělení "METHOD SP PATH SP VERSION"; bez ohledu na zbytek hlaviček.
  const size_t sp1 = request_line.find(' ');
  if (sp1 == std::string::npos) return reply(400, "Bad Request", "text/plain", "bad request\n");
  const size_t sp2 = request_line.find(' ', sp1 + 1);
  const std::string method = request_line.substr(0, sp1);
  std::string path = sp2 == std::string::npos ? request_line.substr(sp1 + 1)
                                              : request_line.substr(sp1 + 1, sp2 - sp1 - 1);
  const size_t q = path.find('?');
  if (q != std::string::npos) path.resize(q);

  if (method != "GET") return reply(405, "Method Not Allowed", "text/plain", "method not allowed\n");
  if (path == "/") {
    return reply(200, "OK", "text/plain; charset=utf-8",
                 "ShadowNet2k server: GET /status for network state\n");
  }
  if (path == "/status") return reply(200, "OK", "application/json", status_json);
  return reply(404, "Not Found", "text/plain", "not found\n");
}

}  // namespace server
}  // namespace sn
