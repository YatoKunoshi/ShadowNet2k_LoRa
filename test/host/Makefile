CXX ?= g++
CXXFLAGS ?= -std=c++17 -O1 -Wall -Wextra -Werror -I../../lib/proto_codec/src -I../../lib/mesh_core/src -I../../lib/crypto/src
MESH_SRC = ../../lib/proto_codec/src/proto_codec.cpp $(wildcard ../../lib/mesh_core/src/*.cpp)
CRYPTO_SRC = ../../lib/crypto/src/chacha20poly1305.cpp
X25519_SRC = ../../lib/crypto/src/x25519.cpp
TX_SRC = ../../lib/mesh_core/src/tx_policy.cpp ../../lib/mesh_core/src/toa_budget.cpp

run: test_host test_crypto test_x25519 test_tx_policy
	./test_host
	./test_crypto
	./test_x25519
	./test_tx_policy

test_host: test_main.cpp $(MESH_SRC)
	$(CXX) $(CXXFLAGS) -o $@ test_main.cpp $(MESH_SRC)

test_crypto: test_crypto.cpp $(CRYPTO_SRC)
	$(CXX) $(CXXFLAGS) -o $@ test_crypto.cpp $(CRYPTO_SRC)

test_x25519: test_x25519.cpp $(X25519_SRC)
	$(CXX) $(CXXFLAGS) -o $@ test_x25519.cpp $(X25519_SRC)

test_tx_policy: test_tx_policy.cpp $(TX_SRC)
	$(CXX) $(CXXFLAGS) -o $@ test_tx_policy.cpp $(TX_SRC)

clean:
	rm -f test_host test_crypto test_x25519 test_tx_policy
.PHONY: run clean
