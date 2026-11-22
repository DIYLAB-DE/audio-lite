# Standalone examples

[Home](../README.md) · [Documentation](../docs/README.md) · [Getting started](../docs/GETTING_STARTED.md) · [API](../docs/API.md) · [Upstream differences](../docs/UPSTREAM.md)

These are independent PlatformIO applications using only audio-lite and framework libraries. They do not require RetroRadio, Picardio, a display, a touch controller or a radio project's configuration.

| Example | What it demonstrates |
| --- | --- |
| [WebStream](WebStream/README.md) | Wi-Fi, time synchronization, I2S initialization and HTTP/HTTPS playback. |
| [LocalFile](LocalFile/README.md) | SPI SD mounting, an absolute VFS path and local-file playback. |

## Shared setup

1. Use an ESP32-S3 board with PSRAM and compatible external I2S hardware. Both profiles assume **8 MB flash and octal PSRAM**, using pioarduino `55.03.37`. Adjust board and memory settings for your actual hardware.
2. Open the example folder as the PlatformIO project. Its `symlink://../..` dependency resolves to the surrounding audio-lite checkout. Keep this directory structure for local use.
3. Copy `include/config.example.h` to `include/config.local.h` inside that example. The local file is ignored by Git. Enter your wiring and, for WebStream, your network and direct audio URL.
4. Build with `pio run -d EXAMPLES/WebStream` or `pio run -d EXAMPLES/LocalFile` from the repository root.
5. When you choose to run on hardware, select the correct upload target in PlatformIO and open the serial monitor at 115200 baud. These examples do not select a USB device automatically.

All GPIOs default to `-1`, and network strings are empty. The unconfigured example compiles but exits setup before initializing audio or storage. Configure distinct, valid pins for your board. Do not reuse flash/PSRAM pins. A codec needing I2C setup, amplifier enable or a power sequence requires that application-side setup before `setPinout()`.

Both examples define the mandatory visualizer hook as a no-op, check PSRAM and initialization results, use one static `Audio` object and keep servicing `audio.loop()`. They deliberately omit automatic reconnect, track queues, UI and optional effects. The [API reference](../docs/API.md) explains how to add callbacks or an effect without blocking the audio task.

## Scope of validation

Both examples are compile-checked in isolated copies with nonempty compile-only configuration, so optimization cannot remove all playback setup as unreachable. This is a build check, not a hardware or listening test. Actual pin assignments, storage, network access and sound must be checked on the user's hardware.

The library supports P4, but these starter projects are S3 profiles. A P4 port needs its board definition, silicon revision, audio hardware setup and appropriate networking support. Existing P4 radio-project test results do not validate arbitrary P4 wiring.

Example source files use [GPL-3.0-only](../LICENSE). No audio media, network credentials or firmware binaries are included.
