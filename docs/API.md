# API reference

[Home](../README.md) · [Documentation](README.md) · [Getting started](GETTING_STARTED.md) · [Examples](../EXAMPLES/README.md) · [Upstream differences](UPSTREAM.md)

The public interface is declared in [Audio.h](../src/Audio.h). PCM effect contracts are in [AudioOutputMixer.h](../src/AudioOutputMixer.h). This page describes the `0.4.0` API. Upstream examples may call methods that are private or absent in this fork.

## Execution model

Keep one active `Audio` object in internal RAM. A host task calls `loop()` and serializes all playback/configuration calls. An internal audio task decodes and writes PCM. Internal locks do not make arbitrary concurrent API calls safe.

After the header of a local file has been parsed, an internal reader task keeps the input buffer filled. It runs on the audio-task core with a priority below the audio task and reads at most `AUDIO_FILE_READER_CHUNK_SIZE` bytes at a time, 32768 by default. The sustained read rate of a local file therefore no longer depends on how often `loop()` runs. The reader accesses the mounted filesystem concurrently with other application tasks, as ESP-IDF FATFS, SPIFFS and LittleFS permit. An application lock held around `loop()` does not cover these reads. `stopSong()`, seeks and source switches wait for at most one running read. Unmount the filesystem only after `stopSong()` has closed the file. `AUDIO_FILE_READER_TASK=0` restores reads in `loop()`.

PCM hooks and effect methods run in the audio task. **Do not allocate, log, wait, perform filesystem/network work or call playback controls there.** Use preallocated bounded storage and synchronize shared application state. Register effects before audio task startup.

Most `audio_info_callback` events are queued and dispatched by `loop()`. `evt_log` is delivered immediately and may originate in the audio task. Keep callbacks brief and queue control actions for the host loop rather than re-entering the library. Text pointers in `msg_t` are borrowed for the callback only. Copy text if it must be retained. The callback itself is static and shared.

## Initialization and source control

| Method | Contract |
| --- | --- |
| `Audio(uint8_t i2sPort = I2S_NUM_0)` | Creates the instance and synchronization primitives. |
| `setPinout(BCLK, LRC, DOUT, MCLK = I2S_GPIO_UNUSED)` | Configures I2S, allocates buffers and starts the audio task. Returns success. Call once and check the result. MCLK runs at 256 times the output rate. On ESP32-P4 all I2S clocks come from the audio PLL, which the instance retunes on every rate change. Do not use the audio PLL for another peripheral at the same time, see [known limits](LIMITATIONS.md). |
| `setOutputEffect(AudioOutputEffect &effect)` | Registers the optional final effect before `setPinout()`. Reserves 2048 bytes of PSRAM. Returns false if registration is too late or allocation fails. |
| `setConnectionTimeout(httpMs, tlsMs)` | Connection timeouts in milliseconds. A zero argument leaves that timeout unchanged. |
| `connecttohost(url, user = nullptr, pwd = nullptr)` | Replaces the source with HTTP/HTTPS playback. Optional Basic authentication. Successful connection setup is not decoder validation. |
| `connecttoFS(path)` | Opens a mounted VFS path with a recognized extension. Container and decoder validation follow during playback. After header parsing, the reader task performs all refills. |
| `loop()` | Services web input, local header parsing, seeks, EOF handling, parser state and queued events. Call frequently, also when paused or idle. |
| `stopSong()` | Stops the current source. Returns the decoder-based playback time in seconds at the moment of the call, zero when unknown. A local file is closed even while paused, after a running read has completed. The internal tasks and effect remain active. |
| `pauseResume()` | Toggles supported playback modes. **True means the toggle was accepted**, not that playback is now paused. Pending PCM is discarded on pause. |
| `isRunning()` | Reads the playback-enabled flag. False while paused or stopped. A source may remain open. This is not proof of audible output. |
| `setTimeOffset(int seconds)` | Requests a relative seek in a local or seekable web file. Requires running playback and known bitrate. True means accepted, not completed. |

Seeking uses Xing mapping, native-FLAC duration mapping or a bitrate-based estimate, followed by format synchronization. It is not sample-accurate. A request beyond the known duration stops playback. Position and time changes can be deferred. Use the EOF event and host application state rather than assuming every successful seek immediately lands on the requested second.

## Volume and channels

| Method | Meaning |
| --- | --- |
| `setVolume(value, curve = 0)` | Clamps to the configured step count. Default range 0–21. The `curve` argument is currently ignored. |
| `setVolumeSteps(steps)` | Rescales current and target volume. The minimum step count is 21. Set before the first application volume value. |
| `setBalance(db)` | Clamps to −16 through +16 dB, centered at zero. Negative favors left, positive favors right. |
| `setTone(low, mid, high)` | Three EQ gains, clamped to −12 through +12 dB. Frequencies come from `settings`. |
| `setStereoWidth(percent)` | 0 gives mono, 100 preserves stereo and up to 200 widens it. |
| `forceMono(enabled)` | Mixes music channels to mono. |
| `swapChannels(enabled)` | Exchanges the music channels. No audible difference for forced-mono music. |

`settings` exposes DMA geometry, EQ frequencies, volume-ramp and HLS threshold settings. Configure DMA before `setPinout()`. EQ frequency changes take effect when `setTone()` recalculates coefficients. That call also enables `IIR_FILTER` for nonzero gains and disables it for three zero gains. `IIR_FILTER` and `VOLUME_CONTROL` control their respective processing stages. Legacy `VU_LEVEL` and `SPECTRUM` fields do not enable the compile-time-disabled features.

## Status and units

| Method | Unit and interpretation |
| --- | --- |
| `getFileSize()` | Source bytes, zero when unknown. |
| `getAudioFilePosition()` | Encoded file position in bytes, after subtracting buffered input. Pending PCM can still put it ahead of audible playback. For a local file it can momentarily be off by up to one reader block, because position and buffer fill are sampled separately. |
| `getAudioCurrentTime()` | Decoder-based seconds, not an I2S playback-head timestamp. |
| `getAudioFileDuration()` | Seconds, zero when unknown. Metadata or bitrate estimates may determine the value. |
| `getSampleRate()` | Source Hz, before optional output resampling. May be read in the visualizer to identify the block's rate. |
| `getBitRate()` | Bits per second, zero while unknown. Nominal bitrate if available, otherwise the computed average. |
| `inBufferFilled()` | Encoded bytes waiting for the decoder. |
| `getI2sUnderruns()` | Atomic count of I2S TX notification-queue overflows. Includes events during idle, pause or startup. Not a lost-sample count. |
| `getTimingSnapshot()` | Optional atomic counters and microsecond timing maxima. Requires `AUDIO_LITE_TIMING` for collection. A snapshot is not transactional. |

Except for the documented atomic diagnostic getters and the visualizer's source-rate query, read status from the host task. Diagnostic counter deltas help investigation but do not prove the presence or absence of audible glitches.

## Three separate PCM extension points

```text
Decoder -> PCM headroom -> visualizer -> volume/EQ -> stereo/mono/channel swap
        -> early output hook -> resampler OR AAC PCM reserve
        -> optional final effect mixer -> I2S
```

PCM uses interleaved signed 32-bit stereo samples. Frame counts count left/right pairs, not individual scalar samples. Full-scale values use the `int32_t` range, although headroom and gain stages may reduce levels.

### Visualizer

```cpp
void audio_visualizer_process_i2s(int32_t *samples,
                                int16_t frames, bool *continueI2S);
```

The application **must define** this function, even as a no-op. It observes source-rate music before volume and EQ. Set `*continueI2S = false` to discard the music block. It runs once during preparation of a new block, not again for partial I2S write retries. An application FFT must use the source rate for that block.

### Early output hook

```cpp
void audio_output_process_i2s(int32_t *samples,
                            int16_t frames, uint32_t sampleRate);
```

This optional hook runs after music gain/EQ/channel processing and before resampling or AAC queuing. `sampleRate` is the **source rate**. A weak no-op implementation is provided. An ordinary application definition overrides it without an `extern "C"` wrapper. It also runs once per new block. It does not generate idle or paused output on its own.

### Final output effect

Derive from `AudioOutputEffect`, then call `setOutputEffect(effect)` before `setPinout()`. Keep the effect alive until the `Audio` object has stopped using it. There is no public unregister operation.

| Effect method | Contract |
| --- | --- |
| `active() const` | Reports pending effect work without blocking or allocating. |
| `render(samples, frames, rate, leftGain, rightGain)` | Mixes into a copy at the **actual I2S rate**. May be called again for a retry. Must not advance effect playback time. |
| `advance(frames, rate)` | Commits only frames actually accepted by I2S, possibly zero. |

The mixer follows resampling and AAC buffering. It preserves source PCM and can generate output while music is paused or absent. Registration reserves one 256-frame stereo work buffer, 2048 bytes. Without registration, no mixer work buffer is allocated.

Honor the supplied left/right gains, including zero gain for mute or zero volume. Do not infer effect time from render-call counts. Music mono/channel swapping occurs before this stage, so the effect is responsible for its own channel content. Synchronize requests from the host task without blocking the audio task.

An effect must handle partial and zero I2S writes without advancing twice. Measure its processing time on your target hardware and keep it within the available audio-task budget.
