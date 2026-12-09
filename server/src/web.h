// SPDX-License-Identifier: GPL-3.0-or-later
// RSS kanál a mini web se stavem sítě. Čisté funkce (testovatelné na hostu).
#pragma once
#include <stdint.h>
#include <deque>
#include <string>
#include "ingest.h"

namespace sn {
namespace server {

// Odstraní řídicí znaky (kromě \n a \t) a escapuje XML/HTML speciální znaky.
std::string xml_escape(const std::string& in);
// RFC 822 datum v UTC, jak ho očekává RSS (např. "Thu, 01 Jan 1970 00:00:00 +0000").
std::string rfc822_utc(uint32_t t);
// RSS 2.0 kanál s přijatými zprávami, nejnovější první.
std::string rss_feed(const std::deque<FeedItem>& items, uint32_t now_s);
// Mini web: souhrn, tabulka buněk a seznam zpráv (vše escapované).
std::string status_html(const Ingest& in, uint32_t now_s);

}  // namespace server
}  // namespace sn
