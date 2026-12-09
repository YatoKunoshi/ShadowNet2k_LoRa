// SPDX-License-Identifier: GPL-3.0-or-later
// Minimální HTTP/1.1 odpovědi pro stav sítě. Čistá funkce bez I/O (testovatelná na hostu).
#pragma once
#include <string>

namespace sn {
namespace server {

// Vrátí kompletní HTTP odpověď na první řádek požadavku ("GET /status HTTP/1.1").
//   GET /        → 200 text/plain (popis služby)
//   GET /status  → 200 application/json (status_json)
//   jiná metoda  → 405
//   jiná cesta   → 404
// Odpověď vždy obsahuje Connection: close (jeden požadavek na spojení).
std::string http_response(const std::string& request_line, const std::string& status_json);

}  // namespace server
}  // namespace sn
