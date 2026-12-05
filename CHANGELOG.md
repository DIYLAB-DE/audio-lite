# Changelog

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
