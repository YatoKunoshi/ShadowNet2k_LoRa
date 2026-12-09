CXX ?= g++
CXXFLAGS ?= -std=c++17 -O1 -Wall -Wextra -Werror -I../../lib/proto_codec/src -I../../lib/mesh_core/src -I../../lib/crypto/src
CRYPTO_SRC = ../../lib/crypto/src/chacha20poly1305.cpp ../../lib/crypto/src/x25519.cpp ../../lib/crypto/src/sha256.cpp
MESH_SRC = ../../lib/proto_codec/src/proto_codec.cpp $(wildcard ../../lib/mesh_core/src/*.cpp) $(CRYPTO_SRC)
TX_SRC = ../../lib/mesh_core/src/tx_policy.cpp ../../lib/mesh_core/src/toa_budget.cpp
SECURE_SRC = ../../lib/mesh_core/src/secure_payload.cpp ../../lib/proto_codec/src/proto_codec.cpp $(CRYPTO_SRC)
SERVER_SRC = ../../server/src/ingest.cpp ../../server/src/http_status.cpp ../../server/src/web.cpp $(SECURE_SRC)
SN_SERVER_SRC = ../../server/src/main.cpp $(SERVER_SRC)

run: test_host test_crypto test_x25519 test_tx_policy test_secure test_sx1262 test_sim test_server sn_server integration
	./test_host
	./test_crypto
	./test_x25519
	./test_tx_policy
	./test_secure
	./test_sx1262
	./test_sim
	./test_server

test_host: test_main.cpp $(MESH_SRC)
	$(CXX) $(CXXFLAGS) -o $@ test_main.cpp $(MESH_SRC)

test_crypto: test_crypto.cpp ../../lib/crypto/src/chacha20poly1305.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_crypto.cpp ../../lib/crypto/src/chacha20poly1305.cpp

test_x25519: test_x25519.cpp ../../lib/crypto/src/x25519.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_x25519.cpp ../../lib/crypto/src/x25519.cpp

test_tx_policy: test_tx_policy.cpp $(TX_SRC)
	$(CXX) $(CXXFLAGS) -o $@ test_tx_policy.cpp $(TX_SRC)

test_secure: test_secure.cpp $(SECURE_SRC)
	$(CXX) $(CXXFLAGS) -o $@ test_secure.cpp $(SECURE_SRC)

test_server: test_server.cpp $(SERVER_SRC)
	$(CXX) $(CXXFLAGS) -I../../server/src -o $@ test_server.cpp $(SERVER_SRC)

sn_server: ../../server/src/main.cpp $(SN_SERVER_SRC)
	$(CXX) $(CXXFLAGS) -I../../server/src -o $@ ../../server/src/main.cpp $(SERVER_SRC)

mock_cell: ../integration/mock_cell.cpp $(SERVER_SRC)
	$(CXX) $(CXXFLAGS) -I../../server/src -o $@ ../integration/mock_cell.cpp $(SERVER_SRC)

integration: sn_server mock_cell
	sh ../integration/run.sh

SX_SRC = ../../firmware/components/sx1262/sx1262.cpp
test_sx1262: test_sx1262.cpp $(SX_SRC)
	$(CXX) $(CXXFLAGS) -I../../firmware/components/sx1262/include -o $@ test_sx1262.cpp $(SX_SRC)

SIM_SRC = ../sim/sim_test.cpp ../../lib/mesh_core/src/cell_fsm.cpp ../../lib/mesh_core/src/cell_select.cpp ../../lib/mesh_core/src/toa_budget.cpp ../../lib/mesh_core/src/tx_policy.cpp ../../lib/proto_codec/src/proto_codec.cpp
test_sim: $(SIM_SRC)
	$(CXX) $(CXXFLAGS) -o $@ $(SIM_SRC)

clean:
	rm -f test_host test_crypto test_x25519 test_tx_policy test_secure test_sx1262 test_sim test_server sn_server mock_cell
.PHONY: run clean integration
