// SPDX-License-Identifier: GPL-3.0-only
#include <Arduino.h>
#include <Audio.h>
#include <WiFi.h>
#include <ctime>

#if __has_include("config.local.h")
#include "config.local.h"
#else
#include "config.example.h"
#endif

// One static Audio instance in internal RAM, never allocated in PSRAM.
static Audio audio;
static bool audioReady = false;

// Required even when the application does not draw a visualizer.
// This callback runs in the audio task. Do not log, allocate or wait here.
void audio_visualizer_process_i2s(int32_t *, int16_t, bool *) {}

void setup() {
    Serial.begin(115200);
    if (ExampleConfig::I2S_BCLK < 0 || ExampleConfig::I2S_LRC < 0 ||
        ExampleConfig::I2S_DOUT < 0 || !ExampleConfig::WIFI_SSID[0] ||
        !ExampleConfig::STREAM_URL[0]) {
        Serial.println("Configure include/config.local.h with your wiring, Wi-Fi and stream URL, then restart.");
        return;
    }
    if (!psramFound()) {
        Serial.println("PSRAM unavailable. Check your board and PlatformIO memory settings.");
        return;
    }

    WiFi.mode(WIFI_STA);
    WiFi.begin(ExampleConfig::WIFI_SSID, ExampleConfig::WIFI_PASSWORD);
    const uint32_t wifiStart = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - wifiStart < 20000) {
        delay(50);
    }
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("Wi-Fi connection timed out. Check configuration and restart.");
        return;
    }

    // HTTPS certificate validation needs valid system time.
    // Synchronize for HTTP too, since an HTTP URL can redirect to HTTPS.
    configTime(0, 0, ExampleConfig::NTP_SERVER);
    const uint32_t timeStart = millis();
    while (time(nullptr) < 1700000000 && millis() - timeStart < 15000) {
        delay(50);
    }
    if (time(nullptr) < 1700000000) {
        Serial.println("Time synchronization failed. Check NTP connectivity and restart.");
        return;
    }

    if (!audio.setPinout(ExampleConfig::I2S_BCLK, ExampleConfig::I2S_LRC,
                         ExampleConfig::I2S_DOUT, ExampleConfig::I2S_MCLK)) {
        Serial.println("Audio initialization failed. Check I2S wiring and PSRAM, then restart.");
        return;
    }
    audioReady = true;
    audio.setVolume(ExampleConfig::VOLUME);
    if (!audio.connecttohost(ExampleConfig::STREAM_URL)) {
        Serial.println("Stream connection failed. Check the direct audio URL and restart.");
    }
}

void loop() {
    if (audioReady) audio.loop();
    // Yield one RTOS tick. Do not put long waits or blocking UI work here.
    vTaskDelay(1);
}
