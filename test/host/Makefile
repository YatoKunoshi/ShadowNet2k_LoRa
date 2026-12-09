CXX ?= g++
CXXFLAGS ?= -std=c++17 -O1 -Wall -Wextra -Werror -I../../lib/proto_codec/src -I../../lib/mesh_core/src
SRC = test_main.cpp ../../lib/proto_codec/src/proto_codec.cpp $(wildcard ../../lib/mesh_core/src/*.cpp)

run: test_host
	./test_host

test_host: $(SRC) $(wildcard ../../lib/*/src/*.h)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC)

clean:
	rm -f test_host
.PHONY: run clean
