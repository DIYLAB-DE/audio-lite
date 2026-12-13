# Differences from ESP32-audioI2S

[Home](../README.md) · [Documentation](README.md) · [Getting started](GETTING_STARTED.md) · [API](API.md) · [Examples](../EXAMPLES/README.md) · [Provenance](PROVENANCE.md)

## The baseline and purpose

Wolle, known as **schreibfaul1**, created [ESP32-audioI2S](https://github.com/schreibfaul1/ESP32-audioI2S). Its audio engine, parsers and integrated decoders are the foundation of audio-lite. This fork combines changes developed for five related applications into one reusable library.

The comparison below refers to **ESP32-audioI2S 3.4.7 at commit [`59bf36b214580ad2d1157748cd0268c9376d6640`](https://github.com/schreibfaul1/ESP32-audioI2S/tree/59bf36b214580ad2d1157748cd0268c9376d6640)**. It is not a claim about the latest upstream version. The pinned [upstream README](https://github.com/schreibfaul1/ESP32-audioI2S/blob/59bf36b214580ad2d1157748cd0268c9376d6640/README.md) and [public header](https://github.com/schreibfaul1/ESP32-audioI2S/blob/59bf36b214580ad2d1157748cd0268c9376d6640/src/Audio.h) provide the upstream reference.

## Different integration choices

| Area | audio-lite choice and consequence |
| --- | --- |
| Internal interfaces | POSIX files, `ps_ptr` storage and TCP/TLS wrappers replace the corresponding Arduino String, FS and client abstractions. Applications still build with Arduino-ESP32. |
| Local files | `connecttoFS(path)` takes an absolute mounted VFS path. Upstream's `fs::FS` argument and file-start-time parameter are not accepted. The application mounts storage. |
| Public API | A smaller public surface focused on playback, status and PCM integration. Upstream speech-service helpers and public output-rate/custom-volume-curve controls are not part of this fork's public API. Some inherited helpers remain private implementation details. |
| Output rate | This fork defaults to the decoded source rate. Internal resampler code remains, but output-rate selection is private. Do not assume fixed 48 kHz output. |
| Visualization | A mandatory application-defined source-rate PCM hook replaces built-in VU/spectrum processing. A no-op hook supports applications without a display. |
| Output processing | An optional early hook and a separate final effect mixer have different positions and rate contracts. They must not be combined into one callback. |
| Codecs | MP3, AAC/M4A, FLAC, Vorbis and WAV remain. Opus is not shipped. |
| Standalone use | New PlatformIO examples demonstrate a stream and an SD file without any of the radio applications. |

The names of many methods and events remain familiar, but an existing upstream application needs an API and configuration review. In contrast, the five applications that supplied the audio-lite forks already used this API family. Their short integration tests found no required functional application changes, with project-specific build settings preserved. That result does not establish compatibility with arbitrary upstream sketches.

## Targeted fixes and retained optimizations

These are concrete changes in the documented fork history, not a general claim that audio-lite is faster or better sounding on every board.

| Change | Purpose |
| --- | --- |
| FLAC pending-output handling | Drain already-decoded PCM in bounded pieces before requesting more input or reaching EOF, including Ogg/FLAC. |
| M4A ESDS bounds checks | Check box sizes, descriptor lengths, available bytes and allocation results before parsing or copying decoder configuration. |
| Output-block preparation | Avoid processing music twice when I2S accepts only part of a block or no frames. This covers the visualizer, early hook, resampler and AAC queue. |
| Optional final mixer | Preserve source buffers and advance effects only by accepted I2S frames. Effects can also play without music. The work buffer is reserved at registration, before task startup. |
| Resource teardown | Stop the internal tasks before destroying decoder, buffers and I2S resources. Preserve the AAC FFT cleanup added in the S3 source. |
| S3 AAC paths | Retain platform-specific working buffers, QMF processing, PCM conversion and IRAM/DRAM placement from the source projects, while preserving P4 paths. No new cross-platform performance benchmark is claimed. |
| AAC PCM reserve and stream refill | Retain the S3 buffering and MP3/AAC rebuffering behavior used by the radio applications. Storage and networking can still stall. |
| Local read size | Expose `AUDIO_SD_READ_CHUNK_SIZE`, default 8192 bytes, for reads in `loop()`. RetroRadio and Picardio use a 4096-byte configuration. A reader task reads ahead in `AUDIO_FILE_READER_CHUNK_SIZE` blocks, default 32768 bytes, after header parsing. |
| I2S clock on ESP32-P4 | Take all I2S clocks from the audio PLL, which the driver tunes to an integer multiple of MCLK, so MCLK, BCLK and WS are divided by an integer. This also allows 88.2 and 96 kHz on P4 before revision 3.0. ESP32-S3 keeps the default source. |
| Native FLAC seek synchronization | The RetroRadio follow-up corrects absolute target mapping and commits position/sample counters after synchronization. It does not resolve every SD timing issue. |
| WAV duration | Take a WAV file's duration from its own format chunk, so it does not depend on the stream that played before. Seeks in the file are limited by this duration. |
| WAV payload and extended header | Take the payload size from the data chunk, limited to the bytes the file holds, so a file plays to its end. Accept the extended format header `WAVE_FORMAT_EXTENSIBLE` when its subformat is integer PCM. |

Source project commits and affected files are listed in [provenance](PROVENANCE.md). See [known limits](LIMITATIONS.md) before choosing a target or planning deployment.

## Choosing a library

Choose audio-lite if its public API and separate PCM stages fit your application and you want the consolidated changes documented here. Check upstream if you need its broader API, Opus, Arduino IDE examples or features added after this fork's baseline. Neither the name “lite” nor a successful firmware build is a memory, speed or audio-quality benchmark.

The inherited project license and decoder notices remain applicable. See [licenses](LICENSES.md), including the already recorded Helix history.
