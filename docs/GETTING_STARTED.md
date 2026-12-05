# Getting started

[Home](../README.md) · [Documentation](README.md) · [API](API.md) · [Examples](../EXAMPLES/README.md) · [Upstream differences](UPSTREAM.md)

## Hardware and toolchain

Use an ESP32-S3 or ESP32-P4 board with working PSRAM and an external I2S DAC, amplifier or codec. Verify its pinout, power, audio format and any required MCLK or codec initialization. audio-lite configures I2S output, not a board's power controller, I2C codec or amplifier-enable pin.

The standalone examples use PlatformIO with **pioarduino `55.03.37` / Arduino-ESP32 `3.3.7`**, C++20 and an ESP32-S3 N8R8 profile. Their board declaration enables octal PSRAM. Adjust it for a different memory configuration. Framework and toolchain files are not bundled with this repository.

Set `-DCORE_DEBUG_LEVEL=0` for a quiet starting point. The library's logging code expects this framework macro even if the board profile does not supply it. The example configurations include it explicitly.

P4 applications have been built and tested in the integration projects. Select the correct P4 silicon revision and board package for your hardware. P4 network connectivity requires board-specific support, such as a companion radio or Ethernet. The S3 Wi-Fi example is not a P4 networking template.

## PlatformIO dependency

Start with an [example](../EXAMPLES/README.md), or pin the release in your project:

```ini
lib_deps =
    https://github.com/DIYLAB-DE/audio-lite.git#v0.3.0
```

Do not keep another copy under the application's `lib/audio-lite`. Avoid simultaneously linking ESP32-audioI2S and audio-lite, since both expose an `Audio` class and overlapping decoder symbols.

The fixed tag `v0.3.0` selects this release. Pinning a Git tag selects library source, not the PlatformIO platform or board configuration. Pin those separately too. For local library development, replace the Git URL with `audio-lite=symlink:///absolute/path/to/audio-lite`. The examples inside a clone use `symlink://../..` so they build that checkout.

## Initialization and ownership

1. Keep **one active `Audio` instance**, normally a global static object in internal RAM. The internal tasks use shared static task storage. Do not allocate the object in PSRAM.
2. Define `audio_visualizer_process_i2s()` once in the application. A no-op definition is sufficient when no visualizer is needed.
3. Initialize the board, filesystem or network in the application. For HTTPS, provide valid system time and retain the framework certificate bundle.
4. Configure DMA settings and, if needed, register an `AudioOutputEffect` **before `setPinout()`**. Keep the effect alive for the lifetime of its registration.
5. Call `setPinout()` once and check its result. It allocates buffers and starts the internal tasks. On failure, do not proceed to connect a source.
6. Set volume and connect to a source. Connection success means setup was accepted, not that decoded sound has reached the speaker.
7. Call `audio.loop()` frequently from the same host task that performs playback controls. Yield to the scheduler without introducing long gaps. Continue calling it while paused or idle.

`stopSong()` stops the source and closes a local file, also from pause. It does not destroy the internal tasks or disable a registered effect. The destructor stops the tasks before releasing playback and I2S resources. Do not destroy the instance from a PCM callback or while another task is using it.

## Local files and read sizes

The application owns the filesystem mount. For an SD card mounted at `/sd`, call:

```cpp
audio.connecttoFS("/sd/music/track.flac");
```

The argument is an absolute **POSIX VFS path**, not an Arduino `SD` object or an `fs::File`. The library opens it with `fopen()`. A file visible as `/music/track.flac` through Arduino's `SD` API still needs the `/sd` prefix here. Keep the mount available throughout playback. See the [SD example](../EXAMPLES/LocalFile/README.md).

`AUDIO_SD_READ_CHUNK_SIZE` limits one local read in `loop()` to 1–65535 bytes. Its default is **8192 bytes**. RetroRadio and Picardio preserve their previous **4096-byte** setting through this build flag:

```ini
build_flags =
    -DAUDIO_SD_READ_CHUNK_SIZE=4096
```

Apply configuration flags consistently to the application and library. This setting does not change decoder frame size or ring-buffer capacity. Smaller reads may shorten an individual blocking read but are not a universal cure for SD latency.

Once the file header has been parsed, an internal reader task keeps the input buffer of about 640 KB filled. It reads up to `AUDIO_FILE_READER_CHUNK_SIZE` bytes at a time, 32768 by default and 512–65535 allowed. The reader yields at least one scheduler tick after each block, so larger blocks raise the sustained rate. A read blocks only the reader task, but it holds the filesystem lock, so other tasks that use the same card can wait for one read. `AUDIO_SD_READ_CHUNK_SIZE` then limits only the reads during header parsing in `loop()`. High-rate files such as 96 kHz WAV or FLAC no longer depend on how often `loop()` runs. The reader task reserves `AUDIO_FILE_READER_STACK_SIZE` bytes of internal RAM, 4096 by default. To keep the previous behavior, with all reads in `loop()`, set:

```ini
build_flags =
    -DAUDIO_FILE_READER_TASK=0
```

The reader task opens no files of its own. It uses the handle from `connecttoFS()` while other tasks may access the same card. If the application unmounts or swaps the card, call `stopSong()` first.

## Compile-time features

See [AudioConfig.h](../src/AudioConfig.h) for defaults. WAV, MP3, AAC, M4A, FLAC and Vorbis codec paths are enabled by default. M4A requires AAC. Opus, built-in VU and built-in spectrum processing are fixed off. Use the visualizer callback for application-side analysis.

`AUDIO_LITE_DIAG` and `AUDIO_LITE_TIMING` are optional diagnostics. Serial logging changes timing, and I2S counters are not a substitute for listening tests. See [known limits](LIMITATIONS.md).

## If the first run fails

| Symptom | Check |
| --- | --- |
| Undefined `audio_visualizer_process_i2s` at link time | Supply the required ordinary C++ definition in an application source file. |
| PSRAM initialization fails | Board memory type, physical PSRAM and compile-time PSRAM configuration. |
| A local file cannot be opened | Card mount, actual VFS prefix, filename case and supported file extension. |
| HTTPS fails | Network/DNS, clock, certificate trust and a direct audio URL. Do not bypass certificate verification. |
| Playback starts but later starves | Host-loop delays, storage/network stalls, callback work and available heap. |
| An effect sounds at the wrong rate | Use the rate passed to `render()` and `advance()`, not the source rate. |

The examples have no automatic reconnect or playlist manager. Add those policies in the host application once basic playback works.
