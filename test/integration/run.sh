#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Integrační test: mock buňka → sn_server (UDP) → HTTP stav / RSS / mini web.
# Spouští se z test/host (kde leží sn_server a mock_cell).
set -eu
KEY=$(printf 'ab%.0s' $(seq 1 32))
UDP=17711
HTTP=18081
MSG="Ahoj ze sítě <test>"

SN_PAYLOAD_KEY="$KEY" ./sn_server --udp "$UDP" --http "$HTTP" 2>/dev/null &
SRV=$!
trap 'kill $SRV 2>/dev/null || true' EXIT

# počkat, až HTTP naslouchá
i=0
until curl -s -o /dev/null "http://127.0.0.1:$HTTP/status"; do
  i=$((i + 1))
  [ "$i" -gt 50 ] && { echo "integration: server did not start"; exit 1; }
  sleep 0.1
done

./mock_cell "$KEY" "$UDP" "$MSG"
sleep 0.3

STATUS=$(curl -s "http://127.0.0.1:$HTTP/status")
RSS=$(curl -s "http://127.0.0.1:$HTTP/rss.xml")
WEB=$(curl -s "http://127.0.0.1:$HTTP/")

fail=0
check() { if printf '%s' "$2" | grep -q -- "$3"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi; }
check "status: buňka z beaconu"        "$STATUS" '"addr":"0x'
check "status: heartbeat započten"     "$STATUS" '"heartbeats":1'
check "status: přijaté rámce 3"        "$STATUS" '"accepted":3'
check "rss: zpráva dešifrovaná"        "$RSS"    'Ahoj ze sítě &lt;test&gt;'
check "rss: čitelný kanál"             "$RSS"    '<rss version="2.0">'
check "web: zpráva escapovaná"         "$WEB"    'Ahoj ze sítě &lt;test&gt;'
check "web: tabulka buněk"             "$WEB"    '<td>0x'

[ "$fail" -eq 0 ] && echo "integration: all passed" || { echo "integration: FAILED"; exit 1; }
