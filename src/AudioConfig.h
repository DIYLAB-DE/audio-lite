#ifndef AUDIO_LITE_AUDIOCONFIG_H
#define AUDIO_LITE_AUDIOCONFIG_H

/**
 * @file AudioConfig.h
 * @brief Compile-time audio-lite configuration.
 * Supported codec switches can be overridden with build flags. Opus, built-in VU and built-in spectrum processing are fixed off. Their legacy code paths remain guarded, but these features cannot be enabled by defining flags. Applications can implement visualizers through the PCM hook.
 */

// ===================================================================
// Decoder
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

// Maximum local-file read bytes per transport call. fread may block for the duration of this read.
#ifndef AUDIO_SD_READ_CHUNK_SIZE
    #define AUDIO_SD_READ_CHUNK_SIZE 8192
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
    #error "AUDIO_CODEC_M4A benötigt AUDIO_CODEC_AAC"
#endif

#if AUDIO_SD_READ_CHUNK_SIZE < 1 || AUDIO_SD_READ_CHUNK_SIZE > 65535
    #error "AUDIO_SD_READ_CHUNK_SIZE muss zwischen 1 und 65535 Bytes liegen"
#endif

#if AUDIO_EQ_HEADROOM_MODE < AUDIO_EQ_HEADROOM_NONE || AUDIO_EQ_HEADROOM_MODE > AUDIO_EQ_HEADROOM_VOLUME_AWARE
    #error "AUDIO_EQ_HEADROOM_MODE ist ungültig"
#endif

#endif // AUDIO_LITE_AUDIOCONFIG_H
