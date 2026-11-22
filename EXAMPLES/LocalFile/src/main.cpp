// SPDX-License-Identifier: GPL-3.0-only
#include <Arduino.h>
#include <Audio.h>
#include <SD.h>
#include <SPI.h>

#if __has_include("config.local.h")
#include "config.local.h"
#else
#include "config.example.h"
#endif

static Audio audio;
static bool audioReady = false;

// The library requires this separate visualizer hook, even as a no-op.
// It runs in the audio task. Do not log, allocate or wait here.
void audio_visualizer_process_i2s(int32_t *, int16_t, bool *) {}

void setup() {
    Serial.begin(115200);
    if (ExampleConfig::I2S_BCLK < 0 || ExampleConfig::I2S_LRC < 0 ||
        ExampleConfig::I2S_DOUT < 0 || ExampleConfig::SD_SCK < 0 ||
        ExampleConfig::SD_MISO < 0 || ExampleConfig::SD_MOSI < 0 ||
        ExampleConfig::SD_CS < 0) {
        Serial.println("Configure include/config.local.h with your I2S and SD wiring, then restart.");
        return;
    }
    if (!psramFound()) {
        Serial.println("PSRAM unavailable. Check your board and PlatformIO memory settings.");
        return;
    }

    SPI.begin(ExampleConfig::SD_SCK, ExampleConfig::SD_MISO,
              ExampleConfig::SD_MOSI, ExampleConfig::SD_CS);
    // Mount an existing card without formatting it. This example does not write files.
    if (!SD.begin(ExampleConfig::SD_CS, SPI, ExampleConfig::SD_CLOCK_HZ,
                  ExampleConfig::MOUNT_POINT, 5, false)) {
        Serial.println("SD mount failed. Check the card, SPI wiring and power, then restart.");
        return;
    }
    if (!audio.setPinout(ExampleConfig::I2S_BCLK, ExampleConfig::I2S_LRC,
                         ExampleConfig::I2S_DOUT, ExampleConfig::I2S_MCLK)) {
        Serial.println("Audio initialization failed. Check I2S wiring and PSRAM, then restart.");
        return;
    }
    audioReady = true;
    audio.setVolume(ExampleConfig::VOLUME);
    // Pass the full POSIX VFS path, not SD or an Arduino File object.
    if (!audio.connecttoFS(ExampleConfig::FILE_PATH)) {
        Serial.println("File open failed. Check the VFS path and supported extension, then restart.");
    }
}

void loop() {
    if (audioReady) audio.loop();
    // Continue servicing the library after EOF. No automatic track replay.
    vTaskDelay(1);
}
