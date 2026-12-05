#ifndef AUDIO_LITE_AUDIOCONFIG_H
#define AUDIO_LITE_AUDIOCONFIG_H

/**
 * @file AudioConfig.h
 * @brief Compile-time audio-lite configuration.
 * Supported codec switches can be overridden with build flags. Opus, built-in VU and built-in spectrum processing are fixed off. Their legacy code paths remain guarded, but these features cannot be enabled by defining flags. Applications can implement visualizers through the PCM hook.
 */

// ===================================================================
// Decoders.
// ===================================================================

#ifndef AUDIO_CODEC_WAV
    #define AUDIO_CODEC_WAV 1
#endif

#ifndef AUDIO_CODEC_MP3
    #define AUDIO_CODEC_MP3 1
#endif

#ifndef AUDIO_CODEC_AAC
    #define AUDIO_CODEC_AAC 1
#endif

#ifndef AUDIO_CODEC_M4A
    #define AUDIO_CODEC_M4A 1
#endif

#ifndef AUDIO_CODEC_FLAC
    #define AUDIO_CODEC_FLAC 1
#endif

#ifndef AUDIO_CODEC_VORBIS
    #define AUDIO_CODEC_VORBIS 1
#endif

// Built-in VU and spectrum are fixed off. Explicit values keep legacy #if expressions unambiguous and compatible with -Wundef.
#define AUDIO_FEATURE_VU 0
#define AUDIO_FEATURE_SPECTRUM 0

// No Opus decoder is shipped. Retain a fixed zero for guarded legacy code paths.
#define AUDIO_CODEC_OPUS 0

// ===================================================================
// Local files.
// ===================================================================

// Maximum bytes per local-file read in loop(). fread blocks the host task for the duration of this read.
// With the reader task, loop() reads only until the file header has been parsed.
#ifndef AUDIO_SD_READ_CHUNK_SIZE
    #define AUDIO_SD_READ_CHUNK_SIZE 8192
#endif

// After header parsing, a low-priority reader task on the audio-task core keeps the input buffer of a local file filled.
// The input buffer then absorbs storage latency, and the sustained read rate no longer depends on how often loop() runs.
// Zero restores transport reads in loop(). Header parsing, seeks, EOF handling and events always remain in loop().
#ifndef AUDIO_FILE_READER_TASK
    #define AUDIO_FILE_READER_TASK 1
#endif

// Maximum bytes per reader-task read. A read stalls neither loop() nor the audio task, and the reader yields at least
// one tick after each block, so larger blocks raise the sustained rate. A read holds the shared filesystem lock for its
// duration, so other tasks using the same storage can wait for one block.
#ifndef AUDIO_FILE_READER_CHUNK_SIZE
    #define AUDIO_FILE_READER_CHUNK_SIZE 32768
#endif

// Reader-task stack in bytes, reserved statically in internal RAM when the reader task is enabled.
#ifndef AUDIO_FILE_READER_STACK_SIZE
    #define AUDIO_FILE_READER_STACK_SIZE 4096
#endif

// ===================================================================
// Diagnostics.
// ===================================================================

// Diagnostics: status every 500 ms in loop() and decoder-error hex dumps. Off by default. Serial output consumes time in the audio path.
#ifndef AUDIO_LITE_DIAG
    #define AUDIO_LITE_DIAG 0
#endif

// Set to one to suppress ICY metadata requests for diagnosis. This also removes web-radio StreamTitle updates.
#ifndef AUDIO_LITE_NO_ICY
    #define AUDIO_LITE_NO_ICY 0
#endif

// ===================================================================
// Tone control.
// ===================================================================

// EQ headroom: none, always enabled, or dependent on current volume.
#define AUDIO_EQ_HEADROOM_NONE 0
#define AUDIO_EQ_HEADROOM_ALWAYS 1
#define AUDIO_EQ_HEADROOM_VOLUME_AWARE 2

#ifndef AUDIO_EQ_HEADROOM_MODE
    #define AUDIO_EQ_HEADROOM_MODE AUDIO_EQ_HEADROOM_VOLUME_AWARE
#endif

// ===================================================================
// Configuration consistency checks.
// ===================================================================

#if AUDIO_CODEC_M4A && !AUDIO_CODEC_AAC
    #error "AUDIO_CODEC_M4A requires AUDIO_CODEC_AAC"
#endif

#if AUDIO_SD_READ_CHUNK_SIZE < 1 || AUDIO_SD_READ_CHUNK_SIZE > 65535
    #error "AUDIO_SD_READ_CHUNK_SIZE must be between 1 and 65535 bytes"
#endif

#if AUDIO_FILE_READER_TASK != 0 && AUDIO_FILE_READER_TASK != 1
    #error "AUDIO_FILE_READER_TASK must be 0 or 1"
#endif

#if AUDIO_FILE_READER_CHUNK_SIZE < 512 || AUDIO_FILE_READER_CHUNK_SIZE > 65535
    #error "AUDIO_FILE_READER_CHUNK_SIZE must be between 512 and 65535 bytes"
#endif

#if AUDIO_FILE_READER_STACK_SIZE < 2048
    #error "AUDIO_FILE_READER_STACK_SIZE must be at least 2048 bytes"
#endif

#if AUDIO_EQ_HEADROOM_MODE < AUDIO_EQ_HEADROOM_NONE || AUDIO_EQ_HEADROOM_MODE > AUDIO_EQ_HEADROOM_VOLUME_AWARE
    #error "AUDIO_EQ_HEADROOM_MODE is invalid"
#endif

#endif // AUDIO_LITE_AUDIOCONFIG_H
