# SPDX-License-Identifier: GPL-3.0-or-later
# Společné jádro: pouze zdroje z lib/ (žádná kopie kódu).
set(SN_LIB "${CMAKE_CURRENT_LIST_DIR}/../../../lib")
idf_component_register(
  SRCS
    "${SN_LIB}/proto_codec/src/proto_codec.cpp"
    "${SN_LIB}/mesh_core/src/cell_fsm.cpp"
    "${SN_LIB}/mesh_core/src/cell_select.cpp"
    "${SN_LIB}/mesh_core/src/reachability.cpp"
    "${SN_LIB}/mesh_core/src/toa_budget.cpp"
    "${SN_LIB}/mesh_core/src/tx_policy.cpp"
    "${SN_LIB}/mesh_core/src/secure_payload.cpp"
    "${SN_LIB}/crypto/src/chacha20poly1305.cpp"
    "${SN_LIB}/crypto/src/x25519.cpp"
    "${SN_LIB}/crypto/src/sha256.cpp"
  INCLUDE_DIRS
    "${SN_LIB}/proto_codec/src"
    "${SN_LIB}/mesh_core/src"
    "${SN_LIB}/crypto/src"
)
