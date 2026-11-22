// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>

// Copy to config.local.h before entering credentials and wiring.
// GPIO -1 deliberately prevents peripheral initialization.
namespace ExampleConfig {
constexpr int I2S_BCLK = -1;
constexpr int I2S_LRC = -1;
constexpr int I2S_DOUT = -1;
constexpr int I2S_MCLK = -1; // Leave unused unless your DAC requires it.
constexpr char WIFI_SSID[] = "";
constexpr char WIFI_PASSWORD[] = "";
constexpr char STREAM_URL[] = ""; // Direct http:// or https:// audio URL.
constexpr char NTP_SERVER[] = "pool.ntp.org";
constexpr uint8_t VOLUME = 5; // Default scale is 0..21. Start quietly.
}
