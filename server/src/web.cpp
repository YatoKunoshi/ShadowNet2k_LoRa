// SPDX-License-Identifier: GPL-3.0-or-later
#include "web.h"
#include <stdio.h>
#include <time.h>

namespace sn {
namespace server {

std::string xml_escape(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  for (char ch : in) {
    const unsigned char c = static_cast<unsigned char>(ch);
    if (c == '\n' || c == '\t') { out += char(c); continue; }
    if (c < 0x20 || c == 0x7F) continue;
    switch (c) {
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '&': out += "&amp;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&apos;"; break;
      default: out += char(c);
    }
  }
  return out;
}

std::string rfc822_utc(uint32_t t) {
  const time_t tt = time_t(t);
  struct tm tmv;
  gmtime_r(&tt, &tmv);
  char buf[64];
  strftime(buf, sizeof buf, "%a, %d %b %Y %H:%M:%S +0000", &tmv);
  return buf;
}

// První řádek zprávy, max 80 B, bez useknuté UTF-8 sekvence na konci.
static std::string first_line(const std::string& s) {
  const size_t e = s.find('\n');
  std::string l = s.substr(0, e);
  if (l.size() > 80) {
    l.resize(80);
    while (!l.empty() && (static_cast<unsigned char>(l.back()) & 0xC0) == 0x80) l.pop_back();
    if (!l.empty() && static_cast<unsigned char>(l.back()) >= 0xC0) l.pop_back();
  }
  return l;
}

std::string rss_feed(const std::deque<FeedItem>& items, uint32_t now_s) {
  std::string x = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<rss version=\"2.0\">\n<channel>\n";
  x += "<title>ShadowNet2k</title>\n<link>/</link>\n<description>Zprávy ze sítě</description>\n";
  x += "<lastBuildDate>" + rfc822_utc(now_s) + "</lastBuildDate>\n";
  for (auto it = items.rbegin(); it != items.rend(); ++it) {
    x += "<item>\n<title>" + xml_escape(first_line(it->text)) + "</title>\n";
    x += "<description>" + xml_escape(it->text) + "</description>\n";
    x += "<pubDate>" + rfc822_utc(it->ts_s) + "</pubDate>\n";
    x += "<guid isPermaLink=\"false\">" + std::to_string(it->src_node) + "-" +
         std::to_string(it->ts_s) + "</guid>\n</item>\n";
  }
  x += "</channel>\n</rss>\n";
  return x;
}

std::string status_html(const Ingest& in, uint32_t now_s) {
  std::string h =
      "<!DOCTYPE html>\n<html lang=\"cs\"><head><meta charset=\"utf-8\">"
      "<title>ShadowNet2k</title></head><body>\n<h1>ShadowNet2k</h1>\n";
  h += "<p>Přijato: " + std::to_string(in.accepted()) + ", zahozeno: " +
       std::to_string(in.rejected()) + ". <a href=\"/rss.xml\">RSS</a> · <a href=\"/status\">JSON</a></p>\n";
  h += "<h2>Buňky</h2>\n<table><tr><th>Adresa</th><th>Stav</th><th>Skoky k IP</th>"
       "<th>ToA %</th><th>Klienti</th><th>Stáří [s]</th></tr>\n";
  for (const auto& kv : in.cells()) {
    const CellRecord& c = kv.second;
    char buf[256];
    snprintf(buf, sizeof buf,
             "<tr><td>0x%08X</td><td>%s</td><td>%u</td><td>%u</td><td>%u</td><td>%u</td></tr>\n",
             unsigned(c.addr), status_name(c.status), unsigned(c.hops_to_ip),
             unsigned(c.toa_pct), unsigned(c.clients), unsigned(now_s - c.last_seen_s));
    h += buf;
  }
  h += "</table>\n<h2>Zprávy</h2>\n<ul>\n";
  for (auto it = in.feed().rbegin(); it != in.feed().rend(); ++it) {
    h += "<li>" + xml_escape(it->text) + "</li>\n";
  }
  h += "</ul>\n</body></html>\n";
  return h;
}

}  // namespace server
}  // namespace sn
