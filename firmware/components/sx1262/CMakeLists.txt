# SPDX-License-Identifier: GPL-3.0-or-later
idf_component_register(
  SRCS "sx1262.cpp" "sx1262_idf.cpp"
  INCLUDE_DIRS "include"
  REQUIRES driver esp_timer esp_rom
)
