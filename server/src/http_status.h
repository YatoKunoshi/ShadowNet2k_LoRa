// SPDX-License-Identifier: GPL-3.0-or-later
// Minimální HTTP/1.1 odpovědi. Čistá funkce bez I/O (testovatelná na hostu).
#pragma once
#include <string>

namespace sn {
namespace server {

// Obsah, který služba vystavuje (sestavený pro každý požadavek).
struct Site {
  std::string status_json;  // GET /status
  std::string rss;          // GET /rss.xml
  std::string html;         // GET /
};

// Vrátí kompletní HTTP odpověď na první řádek požadavku ("GET /status HTTP/1.1").
//   GET /          → 200 text/html (mini web)
//   GET /status    → 200 application/json
//   GET /rss.xml   → 200 application/rss+xml
//   jiná metoda    → 405, jiná cesta → 404, nesmyslný řádek → 400
// Odpověď vždy obsahuje Connection: close.
std::string http_response(const std::string& request_line, const Site& site);

}  // namespace server
}  // namespace sn
