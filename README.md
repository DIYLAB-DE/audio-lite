# audio-lite

[Documentation](docs/README.md) · [Getting started](docs/GETTING_STARTED.md) · [API](docs/API.md) · [Examples](EXAMPLES/README.md) · [Upstream differences](docs/UPSTREAM.md) · [Licenses](docs/LICENSES.md)

An audio playback library for **ESP32-S3 and ESP32-P4 with PSRAM and external I2S audio hardware**. Use it in your own application or as the shared audio engine for RetroRadio, Picardio and their display variants.

audio-lite is a modified version of **[ESP32-audioI2S by Wolle / schreibfaul1](https://github.com/schreibfaul1/ESP32-audioI2S)**. It builds on his streaming, container parsing and decoder integration work. The documented upstream baseline is version 3.4.7, commit [`59bf36b`](https://github.com/schreibfaul1/ESP32-audioI2S/tree/59bf36b214580ad2d1157748cd0268c9376d6640).

**Version: [`0.4.0`](https://github.com/DIYLAB-DE/audio-lite/tree/v0.4.0).** Pin the exact tag for reproducible application builds. Read the [release notes](docs/releases/v0.4.0.md) and [known limits](docs/LIMITATIONS.md).

## What it provides

- MP3, AAC, M4A/AAC, FLAC, Ogg/FLAC, Ogg/Vorbis and WAV playback.
- HTTP/HTTPS streams and files opened through an ESP-IDF VFS path.
- Volume, balance, three-band EQ, mono, stereo width and channel swapping.
- Separate source-rate visualizer and early output hooks, plus an optional final output effect.
- Local-file read-ahead in a dedicated task for high-rate files, FLAC pending-output handling and M4A descriptor bounds checks.
- Retained S3 AAC optimizations, AAC PCM buffering, stream rebuffering and P4 code paths.

Applications still use **PlatformIO and Arduino-ESP32**. Internally, audio-lite uses ESP-IDF facilities, POSIX files and TCP/TLS socket wrappers. It is not a standalone ESP-IDF component or a drop-in replacement for every upstream API. Opus and built-in VU/spectrum processing are not included. See [what changed and what did not](docs/UPSTREAM.md).

## Start with a small application

The [EXAMPLES](EXAMPLES/README.md) directory contains independent PlatformIO projects. No radio UI, display driver or project-specific application code is required.

| Example | Purpose |
| --- | --- |
| [WebStream](EXAMPLES/WebStream/README.md) | Connect an ESP32-S3 to Wi-Fi and play an HTTP/HTTPS audio URL. |
| [LocalFile](EXAMPLES/LocalFile/README.md) | Mount an SD card over SPI and play a local audio file. |

Both starter profiles target an ESP32-S3 with 8 MB flash and octal PSRAM. Configure your actual board, DAC and GPIOs first. The library also supports P4 applications, but these two starter profiles do not configure P4 boards or their network companions.

For an existing project, pin the release:

```ini
lib_deps =
    https://github.com/DIYLAB-DE/audio-lite.git#v0.4.0
```

Remove any competing `lib/audio-lite` copy from that application. The tag remains fixed. A later library change gets a new version and a new tag. For local library development, see [Getting started](docs/GETTING_STARTED.md).

Every application must define the visualizer hook, even if it does nothing:

```cpp
#include <Audio.h>

void audio_visualizer_process_i2s(int32_t *, int16_t, bool *) {}
```

Continue with [setup and lifecycle](docs/GETTING_STARTED.md), then the [API and PCM callback contracts](docs/API.md).

## Attribution and licenses

The inherited project license is [GNU GPL version 3](LICENSE). Decoder-specific notices and terms remain in their source files and in [LICENSES](LICENSES/). The [license inventory](docs/LICENSES.md) includes the documented Helix source chain and the inherited licensing qualification.

[Provenance](docs/PROVENANCE.md) identifies the source project commits and imported components.
