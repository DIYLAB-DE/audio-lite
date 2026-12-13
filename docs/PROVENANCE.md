# Provenance

[Home](../README.md) · [Documentation](README.md) · [Upstream differences](UPSTREAM.md) · [Licenses](LICENSES.md)

## Original project

audio-lite derives from Wolle / schreibfaul1's ESP32-audioI2S **3.4.7**, documented at [`59bf36b214580ad2d1157748cd0268c9376d6640`](https://github.com/schreibfaul1/ESP32-audioI2S/tree/59bf36b214580ad2d1157748cd0268c9376d6640). The shared library combines changes from five application-specific forks. Original copyright and license notices are retained.

## Source revisions

These are project revisions identifying the origin of imported code, not release tags of the shared library.

| Source project | Source commit | Contribution |
| --- | --- | --- |
| RetroRadioCrowPanelS3 | `a717645ea146f56e2cef07badc04d31794c1a507` | Starting library, including S3 AAC optimization, buffering and FFT cleanup. |
| RetroRadio | `b778f2e5a66493913afea6ef11b36ce2b4a401f4` | FLAC pending-output handling and the 4096-byte local-read reference. |
| Picardio | `926195f5fc5efa9d7276bd9c94c9453400775dfd` | M4A ESDS bounds checks and optional final mixer. |
| RetroRadioTab5 | `50618d93e4893752f5dc22a8ea63b18ac3dd35e7` | P4 compatibility reference. |
| RetroRadioCrowPanel10 | `91d18acba67c789ca7c78413fc89275a2dfbfa59` | P4 reference and development source of public RetroRadioCrowPanel. |

## Imported components

- The starting `src/` tree and license texts come from the CrowPanelS3 revision above.
- RetroRadio's FLAC work affects `src/flac_decoder/flac_decoder.{h,cpp}` and pending-output processing in `src/Audio.cpp`.
- `src/AudioConfig.h` and `src/Audio.cpp` expose the formerly fixed local-read size through `AUDIO_SD_READ_CHUNK_SIZE`.
- Picardio's M4A bounds checks are in `src/Audio.cpp`. Its mixer contributes `src/AudioOutputMixer.h` and integration in `src/Audio.{h,cpp}`.
- The weak default in `src/AudioOutputHook.cpp`, separate visualizer contract, effect registration and task/resource teardown are shared-library integration work in `src/Audio.{h,cpp}` and `src/AudioOutputMixer.h`.
- The native FLAC seek follow-up derives from RetroRadio revision `3339f3cfa4f43732e6ca6bf6d0717087bfe8f354` and affects `src/Audio.{h,cpp}`.
- The local-file reader task is original shared-library work in `src/Audio.{h,cpp}` and `src/AudioConfig.h`. It was not imported from an application revision.
- The audio PLL as I2S clock source on chips that have one is shared-library work in `src/Audio.cpp`. It implements a proposal from a clock analysis in the RetroRadioTab5 project and was not imported from an application revision.
- The WAV duration from the file's own format chunk is shared-library work in `src/Audio.cpp`. It was not imported from an application revision.
- The WAV payload size from the data chunk and the extended WAV format header are shared-library work in `src/Audio.cpp` and `src/audiolib_structs.hpp`. They were not imported from an application revision.
- The standalone examples are original audio-lite project code. No audio media are bundled.

The P4 references did not replace the newer S3 decoder files. Component origins and terms, including the Helix import chain, are documented in [licenses](LICENSES.md).
