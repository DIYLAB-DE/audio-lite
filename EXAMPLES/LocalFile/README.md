# LocalFile

[All examples](../README.md) · [Home](../../README.md) · [Getting started](../../docs/GETTING_STARTED.md) · [API](../../docs/API.md)

Play one audio file from an SD card connected over SPI, using an ESP32-S3 with PSRAM and external I2S audio hardware.

## Configure and build

Copy [config.example.h](include/config.example.h) to `include/config.local.h`. Enter distinct, board-appropriate I2S and SPI GPIOs:

| Setting | Meaning |
| --- | --- |
| `I2S_BCLK`, `I2S_LRC`, `I2S_DOUT` | DAC/amplifier bit clock, word select and audio data GPIOs. |
| `I2S_MCLK` | Optional master clock. Leave `-1` if unused. |
| `SD_SCK`, `SD_MISO`, `SD_MOSI`, `SD_CS` | SPI SD-card wiring. |
| `SD_CLOCK_HZ` | Initial SPI clock, default 4 MHz. |
| `MOUNT_POINT` | POSIX VFS mount prefix, default `/sd`. |
| `FILE_PATH` | Full VFS path, default `/sd/music/test.flac`. |
| `VOLUME` | Initial 0–21 volume. The example starts at 5. |

Put a supported audio file on the card. With the default settings, the card contains `music/test.flac`, while the library receives `/sd/music/test.flac`. Keep `FILE_PATH` consistent with `MOUNT_POINT`. WAV, MP3, AAC/M4A and Ogg files can be used with a matching supported extension.

Review [platformio.ini](platformio.ini) for your board's flash and PSRAM configuration. From the repository root:

```sh
pio run -d EXAMPLES/LocalFile
```

This example uses SPI SD, not SDMMC. Adapt the mount step if your board uses another interface. The library itself only needs the mounted VFS path.

## Behavior

The example mounts an existing card with formatting disabled, configures I2S, sets volume and opens the file. It does not write files, select the next track or automatically replay after EOF. `audio.loop()` remains serviced after playback ends.

The Arduino `SD` object is used only by the application to mount the card. The audio call is `connecttoFS(FILE_PATH)`, with no `SD` parameter. Keep the filesystem mounted while audio-lite uses the file.

Once the file header has been parsed, the library's reader task reads the file ahead in blocks of `AUDIO_FILE_READER_CHUNK_SIZE`, 32768 bytes by default. `AUDIO_SD_READ_CHUNK_SIZE`, 8192 bytes by default, limits only the reads in `loop()` during header parsing. An application can choose other values through build flags, as described in [Getting started](../../docs/GETTING_STARTED.md#local-files-and-read-sizes). Actual SD latency and audio continuity require a device test.
