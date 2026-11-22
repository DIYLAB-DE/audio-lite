// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>

// Copy to config.local.h and enter GPIOs for your board.
// I2S and SPI pins must be distinct and available on your hardware.
namespace ExampleConfig {
constexpr int I2S_BCLK = -1;
constexpr int I2S_LRC = -1;
constexpr int I2S_DOUT = -1;
constexpr int I2S_MCLK = -1; // Leave unused unless your DAC requires it.
constexpr int SD_SCK = -1;
constexpr int SD_MISO = -1;
constexpr int SD_MOSI = -1;
constexpr int SD_CS = -1;
constexpr uint32_t SD_CLOCK_HZ = 4000000;
constexpr char MOUNT_POINT[] = "/sd";
constexpr char FILE_PATH[] = "/sd/music/test.flac";
constexpr uint8_t VOLUME = 5; // Default scale is 0..21. Start quietly.
}
