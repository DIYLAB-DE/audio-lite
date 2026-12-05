# Known limits

[Home](../README.md) · [Documentation](README.md) · [Getting started](GETTING_STARTED.md) · [API](API.md) · [Examples](../EXAMPLES/README.md)

Known limitations of version `0.3.0` are listed below.

- Playback quality depends on the board, storage, networking and how frequently the application services `audio.loop()`. Local files depend on `loop()` only for header parsing, seeks and EOF handling, since an internal reader task refills them. Web sources still depend on `loop()` throughout. Successful compilation does not establish uninterrupted sound.
- The local-file reader task accesses the mounted filesystem from its own task. The filesystem driver must permit access from several tasks. Sustained card throughput still limits the highest playable rate.
- Use one active `Audio` instance. The application supplies filesystem mounting, network access and board-specific DAC or codec setup.
- The supported targets are ESP32-S3 and ESP32-P4 with PSRAM. P4 silicon revisions and individual display or audio boards require matching board support. There is no blanket hardware acceptance for every P4 board.
- Opus, built-in VU/spectrum processing and several upstream APIs are absent. See [upstream differences](UPSTREAM.md).
- Both standalone examples have been compiled, but have not been flashed or evaluated by listening. Their GPIOs and network credentials are intentionally unconfigured. Adapt them to your own hardware.
- Existing checks do not establish exhaustive codec, stream-service or long-duration playback coverage.
