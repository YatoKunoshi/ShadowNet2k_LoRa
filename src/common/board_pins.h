// SPDX-License-Identifier: GPL-3.0-or-later
// Piny XIAO ESP32-S3 (D0..D10 + SPI). Upravte podle vaší desky/propojení.
#pragma once
#include <Arduino.h>

// SX1262 (868 MHz)
constexpr int PIN_LORA_NSS  = D7;
constexpr int PIN_LORA_RST  = D0;
constexpr int PIN_LORA_BUSY = D1;
constexpr int PIN_LORA_DIO1 = D2;
// SPI sběrnice sdílená s W5500 (jen buňka)
constexpr int PIN_SPI_SCK   = D8;
constexpr int PIN_SPI_MISO  = D9;
constexpr int PIN_SPI_MOSI  = D10;
// W5500 (fw-cell)
constexpr int PIN_ETH_NSS   = D3;
constexpr int PIN_ETH_RST   = D4;
constexpr int PIN_ETH_INT   = D5;
// Uživatelské tlačítko (fw-client: zapnutí servisního 2,4 GHz režimu)
constexpr int PIN_SERVICE_BTN = D6;
