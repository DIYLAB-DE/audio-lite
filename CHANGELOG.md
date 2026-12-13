# Changelog

## 0.5.0 - 2026-12-13

WAV files with the extended format header play, and every WAV file plays to the end of its data chunk.

- WAV files with the extended format header `WAVE_FORMAT_EXTENSIBLE` play when their samples are integer PCM. Some encoders write this header for high-resolution files, ffmpeg for example for 24- and 32-bit files and for 96 kHz. Before, such files stopped at the header with `format code is not 1 (PCM)`.
- Float samples and other subformats still stop at the header, now with `WAVE_FORMAT_EXTENSIBLE subformat is not PCM`. An incomplete extended header stops with `WAVE_FORMAT_EXTENSIBLE fmt chunk is incomplete`. WAV files with more than two channels are still rejected.
- The payload of a WAV file has the size of its data chunk. Before, the library subtracted 44 bytes from it, so every WAV file ended 44 bytes early, about 0.25 ms at 44.1 kHz 16-bit stereo, and a data chunk below 44 bytes was read as almost 4 GB.
- A WAV file that holds fewer bytes than its data chunk declares ends at its real end and reports its real duration. A seek into the last 44 bytes of a file is no longer rejected.
- Both errors were present since 0.2.0. The public API is unchanged.

See [release notes](docs/releases/v0.5.0.md) and [known limits](docs/LIMITATIONS.md).

## 0.4.1 - 2026-12-08

WAV files report their real duration. Before, the duration depended on the stream that played before the file.

- `getAudioFileDuration()` of a WAV file comes from the size of its data chunk and the bitrate in its format chunk. Before, the library used the sample rate, channel count and bit depth of the previous stream, because the output takes over the new format only with the first decoded block. A 20 s file at 96 kHz played after a 48 kHz stream reported 39 s, a 10 s file at 44.1 kHz played after a 96 kHz file reported 4 s.
- 24- and 32-bit files were wrong after any stream, mono and 8-bit files after a stereo or 16-bit stream. The duration is now rounded to whole seconds. Before, it was truncated, and a file of exactly 10 s reported 9 s even with an unchanged format.
- `setTimeOffset()` limits a seek by this duration. A seek inside the real length of a WAV file no longer stops playback. After a seek, the playback time is recalculated from the duration and now matches the position in the file.
- The error was present since 0.2.0. The public API and the library's messages are unchanged.

See [release notes](docs/releases/v0.4.1.md) and [known limits](docs/LIMITATIONS.md).

## 0.4.0 - 2026-12-08

On ESP32-P4 all I2S clocks come from the audio PLL. MCLK, BCLK and WS are divided from it by an integer, so their period no longer alternates. ESP32-S3 is unchanged.

- On ESP32-P4 the I2S driver tunes the audio PLL to an integer multiple of MCLK on every sample-rate change. Before, MCLK was divided fractionally from the 40 MHz crystal on P4 before revision 3.0 and from a 160 MHz PLL from revision 3.0 on. Its period alternated between two lengths, for example 75 and 100 ns at 44.1 kHz on P4 before revision 3.0, and BCLK and WS followed. A DAC that derives its conversion clock from MCLK could play distorted.
- On ESP32-P4 before revision 3.0, 88.2 and 96 kHz output becomes possible. Before, the ESP-IDF driver rejected these rates because the crystal is too slow for them, and the output kept the previous rate.
- The audio PLL runs at one frequency only. Do not use it for another peripheral at the same time.
- ESP32-S3 has no audio PLL and keeps its clock source.

See [release notes](docs/releases/v0.4.0.md) and [known limits](docs/LIMITATIONS.md).

## 0.3.0 - 2026-12-05

Local files are read ahead in a dedicated task, so 96 kHz WAV and FLAC files no longer stall. A local file that was paused before a stop or a track change is now closed, and all library messages are English.

- Local files are refilled by an internal reader task once their header has been parsed. It runs on the audio-task core below the audio-task priority and reads at most `AUDIO_FILE_READER_CHUNK_SIZE` bytes at a time. High-rate WAV and FLAC files, such as 96 kHz, no longer stall when the application calls `loop()` too rarely, and `loop()` no longer blocks on card reads during playback.
- New build options: `AUDIO_FILE_READER_TASK` (default `1`, `0` restores reads in `loop()`), `AUDIO_FILE_READER_CHUNK_SIZE` (default 32768 bytes per reader-task read) and `AUDIO_FILE_READER_STACK_SIZE` (default 4096 bytes of internal RAM). `AUDIO_SD_READ_CHUNK_SIZE` keeps limiting reads in `loop()`.
- `stopSong()`, seeks and source switches wait for at most one running read before they touch the file.
- The reader accesses the filesystem from its own task. An application lock held around `loop()` no longer covers these reads.
- Diagnostic builds additionally report the reader task and, with `AUDIO_LITE_TIMING`, the output timing per interval.
- `stopSong()` closes a local file even while playback is paused. Before, a stop or a new `connecttoFS()` from pause left the previous file open. Each track change from pause leaked one file handle, until opening files failed at the open-file limit. The error was present in 0.2.0.
- A failed HTTP range request during a web-file seek is detected where it occurs. Before, the wrong result was checked and a misleading follow-up error was logged.
- The documentation of `stopSong()` states its actual return value, the playback time in seconds, not a file position.
- All remaining German log and build-error messages are English. Applications that match library log text must adapt.

See [release notes](docs/releases/v0.3.0.md) and [known limits](docs/LIMITATIONS.md).

## 0.2.0 - 2026-11-22

Product-only distribution with library source, standalone examples, English user documentation, provenance and license texts.

The shared library combines FLAC pending-output and seek corrections, M4A bounds checks, separate PCM hooks and an optional final mixer. S3/P4 paths and existing buffering remain intact.

See [release notes](docs/releases/v0.2.0.md) and [known limits](docs/LIMITATIONS.md).
