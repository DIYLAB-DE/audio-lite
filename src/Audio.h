#ifndef AUDIO_LITE_AUDIO_H
#define AUDIO_LITE_AUDIO_H

/**
 * @file Audio.h
 * @brief Public audio-lite interface.
 * An ESP-IDF-based derivative of ESP32-audioI2S 3.4.7 for Arduino ESP32 projects. The public API is deliberately smaller than upstream. connecttoFS() takes a POSIX path instead of an Arduino fs::FS object. See docs/API.md and docs/UPSTREAM.md for compatibility details.
 */

#include "AudioConfig.h"
#include "AudioOutputMixer.h"

// Timing instrumentation without continuous logging. Enable for both application
// and library with -DAUDIO_LITE_TIMING=1 when needed.
#ifndef AUDIO_LITE_TIMING
    #define AUDIO_LITE_TIMING 0
#endif

#include "AudioBuffer.h"
#include "Decoder.h"
#include "audiolib_structs.hpp"
#include "psram_unique_ptr.hpp"
#include "NetSocket.h"
#include "TcpSocket.h"
#include "TlsSocket.h"

#include <driver/i2s_std.h>
#include <esp_dsp.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <esp_log.h>

#include <array>
#include <atomic>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

inline constexpr const char *AUDIO_LOG_TAG = "audio-lite"; ///< Library log tag.
class NetSocket;

// ===================================================================
// Audio
// ===================================================================

/**
 * @brief Plays HTTP streams and local files through I2S.
 * Owns an I2S channel, input buffer, source and decoder. Not copyable or movable. Use one active instance because the internal tasks use shared static storage.
 * Serialize public control calls and loop() in one host task. Internal locks coordinate that task with the internal decode/output and file-reader tasks, but do not make arbitrary concurrent API calls safe. Keep the instance in internal RAM for the I2S callback. Static storage is suitable.
 * @note PCM hooks and effects run in the internal audio task. Read-only diagnostics explicitly documented as atomic may be queried elsewhere.
 */
class Audio
{
public:
    // ===================================================================
    // Construction.
    // ===================================================================

    /**
     * @brief Creates an instance and synchronization primitives.
     * @param i2sPort I2S port to use.
     * The I2S channel and audio task are initialized by setPinout().
     */
    explicit Audio(uint8_t i2sPort = I2S_NUM_0);

    /**
     * @brief Stops the audio task before releasing playback, decoder, buffers and I2S resources.
     * Do not destroy the instance from an audio hook or while another task is using it.
     */
    ~Audio();

    Audio(const Audio &) = delete;
    Audio &operator=(const Audio &) = delete;
    Audio(Audio &&) = delete;
    Audio &operator=(Audio &&) = delete;

    // ===================================================================
    // Events
    // ===================================================================

    /**
     * @brief Event type reported to the host.
     * Names and ordering retain upstream compatibility even when an application ignores some events.
     */
    typedef enum
    {
        evt_info = 0,      ///< General status message.
        evt_id3data,       ///< ID3 tag data.
        evt_eof,           ///< End of file or stream.
        evt_name,          ///< Station name.
        evt_icydescription,///< ICY stream description.
        evt_streamtitle,   ///< Current stream title.
        evt_bitrate,       ///< Bitrate, also available numerically in msg_t::arg1.
        evt_icyurl,        ///< Station ICY URL.
        evt_icylogo,       ///< Station logo URL.
        evt_genre,         ///< Genre from ICY metadata.
        evt_lasthost,      ///< Last connected host.
        evt_image,         ///< Embedded cover image, positions in msg_t::vec.
        evt_lyrics,        ///< Lyrics.
        evt_log,           ///< Library log message.
    } event_t;

    /**
     * @brief Event payload.
     * For evt_bitrate, arg1 contains the parsed numeric bitrate. For evt_image, vec contains alternating image positions and lengths. Other fields depend on the event.
     * @warning msg and s are library-owned and valid only during the callback. Copy any text that must outlive it.
     */
    typedef struct _msg
    {
        const char *msg = nullptr;      ///< Event text.
        const char *s = nullptr;        ///< Event name, or log level for evt_log.
        event_t e = (event_t)0;         ///< Event type.
        int32_t i2s_num = 0;            ///< I2S port of the reporting instance.
        int32_t arg1 = 0;               ///< First event-specific numeric value.
        int32_t arg2 = 0;               ///< Second event-specific numeric value.
        std::vector<uint32_t> vec = {}; ///< Position/length pairs for evt_image.
    } msg_t;

    /**
     * @brief Shared callback receiving library events.
     * Set before playback. With no callback, events are discarded. Most events are queued and delivered by loop() in the host task. evt_log is delivered immediately and may originate in the audio task.
     * @warning Keep callbacks brief. Blocking loop() prevents transport refill. Queue application actions instead of re-entering playback methods or updating UI state from an arbitrary logging context.
     */
    inline static std::function<void(msg_t i)> audio_info_callback;

    // ===================================================================
    // Configuration.
    // ===================================================================

    /**
     * @brief Configures I2S pins, allocates buffers and starts the audio task.
     * @param BCLK Bit clock GPIO.
     * @param LRC Left/right word-select GPIO.
     * @param DOUT Audio data output GPIO.
     * @param MCLK Optional master clock, default I2S_GPIO_UNUSED.
     * @return true on successful initialization.
     * Configure DMA geometry and any effect before this call, then call it once before playback from the host task. Check the result before connecting a source. The Audio instance must reside in internal RAM and PSRAM must be available.
     * MCLK runs at 256 times the output rate. On ESP32-P4 all I2S clocks come from the audio PLL, which the instance retunes on every rate change. Do not use the audio PLL for another peripheral at the same time.
     */
    bool setPinout(uint8_t BCLK, uint8_t LRC, uint8_t DOUT, int8_t MCLK = I2S_GPIO_UNUSED);

    /**
     * @brief Registers an optional effect after resampling and the AAC PCM queue.
     * @param effect Effect whose lifetime includes all use by this Audio instance.
     * @return false if the audio task is running or PSRAM allocation fails.
     * Call from the host task before setPinout(). Reserves 2048 bytes of PSRAM once. No mixer buffer is allocated without registration. The effect survives source changes and may play while paused or without a decoder. Effect callbacks must not block, log or allocate.
     */
    bool setOutputEffect(AudioOutputEffect &effect);

    /**
     * @brief Sets connection timeouts.
     * @param timeout_ms Plain HTTP connection timeout in milliseconds.
     * @param timeout_ms_ssl TLS connection timeout in milliseconds.
     * Zero leaves the corresponding timeout unchanged. The URL scheme selects which timeout applies. Call from the host task.
     */
    void setConnectionTimeout(uint16_t timeout_ms, uint16_t timeout_ms_ssl);

    /**
     * @brief Runtime settings retaining upstream field names, including BUFFER_TRESHOLD_HLS.
     * Built-in VU and spectrum processing are disabled at compile time. Changing their fields does not enable those features. Configure DMA before setPinout(). EQ frequencies take effect when setTone() recalculates coefficients.
     */
    struct audioSettings
    {
        uint16_t DMA_DESC_NUM = 32;                ///< Number of I2S DMA buffers.
        uint16_t DMA_FRAME_NUM = 256;              ///< Frames per DMA buffer.
        uint16_t FREQ_LS_HZ = 500;                 ///< Low-shelf corner frequency.
        uint16_t FREQ_PEAK_HZ = 1800;              ///< Peaking-EQ center frequency.
        uint16_t FREQ_HS_HZ = 6000;                ///< High-shelf corner frequency.
        float QUALITY_SLOPE = 0.707f;              ///< Shelf-filter quality factor.
        uint16_t PEAK_HOLD_SAMPLES = 2000;         ///< Legacy VU peak-hold duration.
        uint8_t PEAK_RELEASE = 1;                  ///< Legacy VU peak-release speed.
        bool VU_LEVEL = false;                     ///< Legacy VU option, processing disabled at compile time.
        bool SPECTRUM = false;                     ///< Legacy spectrum option, processing disabled at compile time.
        bool IIR_FILTER = true;                    ///< Enable EQ processing.
        bool VOLUME_CONTROL = true;                ///< Enable volume and balance processing.
        float VOL_FADING_SPEED = 50.0f;            ///< Volume ramp speed, 1.0 fast through 100.0 slow.
        uint32_t BUFFER_TRESHOLD_HLS = UINT16_MAX; ///< HLS-TS start/refill threshold in bytes.
    } settings;

    // ===================================================================
    // Connection and source.
    // ===================================================================

    /**
     * @brief Connects to an HTTP or HTTPS source.
     * @param host Complete http:// or https:// URL.
     * @param user Optional Basic authentication username.
     * @param pwd Optional Basic authentication password.
     * @return true when connection setup succeeds, not a guarantee of decodable audio.
     * Replaces the current source and parses playlist or stream responses in subsequent loop() calls. TLS verifies the server against the framework certificate bundle. Provide working network connectivity and valid system time before HTTPS. Call from the host task.
     */
    bool connecttohost(const char *host, const char *user = nullptr, const char *pwd = nullptr);

    /**
     * @brief Opens a local file through the ESP-IDF VFS.
     * @param path Absolute mounted path, for example /sd/music/track.mp3.
     * @return true if opening a file with a recognized extension succeeds. Decoder/header validation happens later.
     * No Arduino fs::FS argument is accepted. The application mounts the filesystem and supplies its actual VFS prefix. Call from the host task.
     * After header parsing, an internal reader task reads the file ahead unless AUDIO_FILE_READER_TASK is zero. The filesystem must therefore permit access from several tasks, as the ESP-IDF FATFS, SPIFFS and LittleFS drivers do. An application lock held around loop() no longer covers these reads. Unmount only after stopSong() has closed the file.
     */
    bool connecttoFS(const char *path);

    // ===================================================================
    // Playback.
    // ===================================================================

    /**
     * @brief Advances transport, parser state and queued event delivery.
     * Call regularly from the host task, including while paused or idle. Decoding and I2S output run in a separate internal task. Local files are read ahead by an internal reader task once their header has been parsed. Header parsing, seeks, EOF handling, events and all web transport remain here, so prolonged gaps can still delay them or exhaust a stream's input reserve. Avoid blocking work in the caller and its event callback.
     */
    void loop();

    /**
     * @brief Stops playback and closes the source.
     * @return Decoder-based playback time in seconds at the moment of the call, zero when unknown.
     * Call from the host task. This stops the source, not the internal tasks or registered output effect. A local file is closed even while paused, after a running read has completed.
     */
    uint32_t stopSong();

    /**
     * @brief Toggles playback and pause for supported source modes.
     * @return true if the toggle was accepted, false for unsupported modes. This is not the resulting pause state.
     * Call from the host task. Pending PCM is discarded on pause. Query isRunning() or track successful toggles to determine the new state.
     */
    bool pauseResume();

    /**
     * @brief Reports the playback-running flag.
     * @return false while paused or stopped, true when playback is enabled.
     * A source may still be open when this is false. It does not prove that audible samples are reaching I2S. Query from the host task.
     */
    bool isRunning();

    // ===================================================================
    // Volume and tone.
    // ===================================================================

    /**
     * @brief Sets the target volume.
     * @param vol Volume clamped to the configured step count. Zero silences output.
     * @param curve Retained for compatibility, currently ignored.
     * Call from the host task. The implementation uses its existing volume curve and ramp.
     */
    void setVolume(uint8_t vol, uint8_t curve = 0);

    /**
     * @brief Sets the volume-step count and rescales the current volume.
     * @param steps Number of volume steps, clamped to a minimum of 21.
     * Set before the first application volume value. The default is 21 steps. Call from the host task.
     */
    void setVolumeSteps(uint8_t steps);

    /**
     * @brief Sets left/right balance.
     * @param balance Value clamped to -16.0 dB (left) through +16.0 dB (right), zero centered.
     * Call from the host task.
     */
    void setBalance(float balance = 0.0f);

    /**
     * @brief Sets the three EQ gains.
     * @param gainLowPass Low-shelf gain in dB.
     * @param gainBandPass Peaking-EQ gain in dB.
     * @param gainHighPass High-shelf gain in dB.
     * Gains are clamped to -12 through +12 dB. Frequencies come from settings. The call enables IIR_FILTER for nonzero gains and disables it when all gains are zero. Call from the host task.
     */
    void setTone(float gainLowPass, float gainBandPass, float gainHighPass);

    /**
     * @brief Sets stereo width.
     * @param width Zero for mono, 100 unchanged, up to 200 for widening. Values above 200 are clamped.
     * Call from the host task.
     */
    void setStereoWidth(uint8_t width);

    /**
     * @brief Forces mono mixing.
     * @param m true to mix both channels.
     * Call from the host task.
     */
    void forceMono(bool m);

    /**
     * @brief Swaps left and right channels before output.
     * @param s true to send left samples in the right I2S slot and vice versa.
     * No effect on forced-mono audio. Call from the host task.
     */
    void swapChannels(bool s);

    // ===================================================================
    // Status queries.
    // ===================================================================

    /**
     * @brief Returns source file size.
     * @return Size in bytes when known, otherwise zero.
     * Call from the host task.
     */
    uint32_t getFileSize();

    /**
     * @brief Returns the encoded file position consumed by the decoder.
     * @return Source read position minus buffered encoded bytes, or zero when unavailable.
     * Pending PCM and I2S buffering can still put this ahead of audible playback. Call from the host task.
     */
    uint32_t getAudioFilePosition();

    /**
     * @brief Returns the decoder-based playback time.
     * @return Time in seconds.
     * This is not an I2S playback-head timestamp and may be approximate. Call from the host task.
     */
    uint32_t getAudioCurrentTime();

    /**
     * @brief Returns the current file duration.
     * @return Seconds, or zero while unknown.
     * Without format duration metadata, the value is estimated from file size and bitrate and may change. Call from the host task.
     */
    uint32_t getAudioFileDuration();

    /**
     * @brief Returns the decoded source sample rate.
     * @return Rate in Hz, before optional output resampling.
     * A visualizer may read it in its PCM callback to associate the rate with that block.
     */
    uint32_t getSampleRate();

    /**
     * @brief Returns the source bitrate.
     * @return Bits per second, zero while unknown. Returns the nominal bitrate when available, otherwise the computed average.
     * Call from the host task.
     */
    uint32_t getBitRate();

    /**
     * @brief Returns input-buffer occupancy.
     * @return Number of encoded bytes not yet consumed by the decoder.
     * Call from the host task.
     */
    uint32_t inBufferFilled();

    /**
     * @brief Returns I2S TX notification-queue overflows since initialization.
     * @return Number of on_send_q_ovf events.
     * Start, pause and stop without PCM also increase this counter. Compare deltas during playback. It is neither a lost-sample count nor a complete dropout detector. The Audio instance must reside in internal RAM for the ISR context, checked by driver callback registration in setPinout().
     * @note Atomic read, callable from any task.
     */
    uint32_t getI2sUnderruns() const { return m_i2sUnderruns.load(std::memory_order_relaxed); }

    /**
     * @brief Timing counters returned by getTimingSnapshot().
     */
    struct TimingSnapshot {
        uint32_t writeCalls = 0;
        uint32_t writeFrames = 0;       ///< Stereo frames actually accepted by the I2S driver.
        uint32_t writeTimeouts = 0;
        uint32_t writeZero = 0;         ///< Write calls accepting no bytes.
        uint32_t writeMaxUs = 0;        ///< Longest i2s_channel_write call, including waiting.
        uint32_t writeGapMaxUs = 0;     ///< Largest gap between one write ending and the next starting.
        uint32_t decodeCalls = 0;
        uint32_t decodeTotalUs = 0;
        uint32_t decodeMaxUs = 0;
        uint32_t prepareCalls = 0;
        uint32_t prepareTotalUs = 0;
        uint32_t prepareMaxUs = 0;
    };

    /**
     * @brief Reads optional timing counters without resetting them.
     * Times are elapsed wall time including task preemption. decode covers decoder->decode(). prepare covers new-block visualization, volume, EQ, mono, early output hook and resampling, excluding I2S waits. Counters wrap modulo 2^32 and maxima saturate at UINT32_MAX. writeGapMaxUs includes pauses and source changes.
     * Individual values are atomic, but the snapshot is not transactional. Values remain zero without AUDIO_LITE_TIMING. Callable from any task.
     */
    TimingSnapshot getTimingSnapshot() const;

    /**
     * @brief Requests a relative seek in a local or seekable web file.
     * @param sec Seconds forward, or negative to seek backward.
     * @return true if accepted. Synchronization and actual seeking are deferred.
     * Requires running playback and a known bitrate. Time-based mappings clamp negative target times to zero. Seeking beyond duration stops playback. Xing-table mapping, native-FLAC duration mapping or average-bitrate estimates determine the target, followed by format alignment. Not sample-accurate and rejected while paused. Call from the host task.
     */
    bool setTimeOffset(int sec);

  private:
    using VolumeCurveFn = std::function<float(float t)>; ///< Volume-control curve.

    typedef enum : uint32_t {
        SR_ORIGIN = 0,
        SR_44100 = 44100,
        SR_48000 = 48000
    } OutputSR_t;

    static constexpr std::array<const char*, 14> EVENT_STR = {
        "info", "id3data", "eof", "station_name", "icy_description", "streamtitle",
        "bitrate (b/s)", "icy_url", "icy_logo", "genre", "lasthost", "cover_image",
        "lyrics", "log",
    }; ///< Names for msg_t::s, in event_t order.

    // Internal helpers and retained upstream methods, not part of the public API.
    audiolib::hwoe_t dismantleHost(const char* host);
    bool             getMute();
    bool             setAudioFilePosition(uint32_t pos);
    bool             setAudioPlayTime(uint16_t sec);
    const char*      getVersion();
    int32_t          getI2sPort();
    uint16_t         getVUlevel();
    uint32_t         getInBufferSize();
    uint32_t         inBufferFree();
    uint8_t          getBitsPerSample();
    uint8_t          getChannels();
    uint8_t          getVolume();
    uint8_t          getVolumeSteps();
    void             setI2sCommFmtLsb(bool commFMT);
    void             setMute(bool mute);
    void             setOutputSampleRate(OutputSR_t sr);
    void             setVolumeCurve(VolumeCurveFn curve);

    // Private helpers.
    bool i2sConfig();
    size_t writePcm(const int32_t *samples, size_t frames, uint32_t timeoutMs);
    /**
     * @brief Writes prepared stereo frames and records I2S diagnostics and optional timing.
     */
    size_t writePcmDirect(const int32_t *samples, size_t frames, uint32_t timeoutMs);
    void drainAacPcm();
    std::unique_ptr<Decoder> createDecoder(const char* type);
    void destroyDecoder();
    bool fsRange(uint32_t range);
    void latinToUTF8(ps_ptr<char>& buff, bool UTF8check = true);
    void htmlToUTF8(char* str);
    void setDefaults(); // Stop playback and restore initial state.
    int32_t audioFileRead();
    int32_t audioFileRead(uint16_t timeout_ms);
    int32_t audioFileRead(uint8_t* buff, size_t len);
    int32_t audioFileRead(uint8_t* buff, size_t len, uint16_t timeout_ms);
    int32_t audioFileSeek(uint32_t position, size_t len = 0);
    uint32_t xingTimeToFilePos(uint32_t sec);
    uint32_t xingFilePosToTime(uint32_t pos);
    void syncSampleCountToFilePos(uint32_t pos);
    void initInBuff();
    bool httpPrint(const char* host);
    bool httpRange(uint32_t range, uint32_t length = UINT32_MAX);
    void processLocalFile();
    void processWebStream();
    void processWebFile();
    void processWebStreamTS();
    void processWebStreamHLS();
    void playAudioData();
    bool readPlayListData();
    const char* parsePlaylistM3U();
    const char* parsePlaylistPLS();
    const char* parsePlaylistASX();
    ps_ptr<char> parsePlaylistM3U8();
    uint16_t accomplishM3u8Url();
    int16_t prepareFirstM3u8Url(ps_ptr<char>& playlistBuff);
    ps_ptr<char> m3u8Redirection(uint8_t* codec);
    void showCodecParams();
    int findNextSync(uint8_t* data, size_t len);
    uint32_t decodeError(int8_t res, uint8_t* data, int32_t bytesDecoded);
    uint32_t decodeContinue(int8_t res, uint8_t* data, int32_t bytesDecoded, int32_t* bytesLeft);
    int sendBytes(uint8_t* data, size_t len);
    void setDecoderItems();
    void calculateAudioTime(uint16_t bytesDecoderIn, uint16_t bytesDecoderOut);
    void showID3Tag(const char* tag, const char* val);
    size_t readAudioHeader(uint32_t bytes);
    int readWavHeader(uint8_t* data, size_t len);
    int readFlacHeader(uint8_t* data, size_t len);
    int readID3Header(uint8_t* data, size_t len);
    int readM4aHeader(uint8_t* data, size_t len);
    size_t processM3u8ID3Header(uint8_t* packet);
    bool setSampleRate(uint32_t hz);
    bool setBitsPerSample(int bits);
    bool setChannels(int channels);
    uint32_t resampleI2Soutput(audiolib::resampler_t& resampler, int32_t* input, uint32_t inputSamples, int32_t* output);
    void playChunk();
    void calculateVUlevel(int32_t* sample);
    void processSpectrum();
    void gainRamp();
    void calculateVolumeLimits();
    void applyVolume(int32_t* sample);
    void showstreamtitle(char* ml);
    bool parseContentType(ps_ptr<char> ct);
    bool parseHttpResponseHeader();
    bool parseHttpRangeHeader();
    bool initializeDecoder();
    esp_err_t i2sStart();
    esp_err_t i2sStop();
    void zeroI2Sbuff();
    void reconfigI2S();
    void stereo2mono(int32_t* buff, uint16_t validSamples);
    void swapLeftRight(int32_t* buff, uint16_t validSamples);
    void applyStereoWidth(int32_t* buff, uint16_t validSamples);
    void iirCalculateCoefficients();
    void updateEqHeadroom();
    void iirFilter(int32_t* samples, int frames);
    uint32_t streamavail() {
        return m_client ? m_client->available() : 0;
    }
    bool tsParsePacket(uint8_t* packet, uint8_t* packetStart, uint8_t* packetLength);
    uint64_t getLastGranulePosition(uint8_t codec);

    // Audio task: decoding and I2S output.
  private:
    void setAudioTaskCore(uint8_t coreID);
    uint32_t getHighWatermark();

  private:
    void startAudioTask(); // Also starts the local-file reader task.
    void stopAudioTask();  // Also stops the local-file reader task.
    static void audioTaskWrapper(void* param);
    void audioTask();
    void performAudioTask();

    // Local-file reader task: read-ahead after header parsing.
    void startFileReader();
    void stopFileReader();
    void enableFileReader();
    static void fileReaderTaskWrapper(void* param);
    void fileReaderTask();
    int32_t readAheadLocalFile();

    // Utility functions.
    bool readMetadata(uint32_t b, uint16_t* readedBytes, bool first = false);
    int32_t getChunkSize(uint16_t* readedBytes, bool first = false);
    bool readID3V1Tag();
    int32_t newInBuffStart(int32_t resumeFilePos);
    bool streamDetection(uint32_t bytesAvail);
    size_t streamDecodeThreshold();
    bool adtsFrameComplete(const uint8_t* data, size_t len);
    uint32_t m4aCorrectResumeFilePos();
    int32_t oggCorrectResumeFilePos();
    int32_t flacCorrectResumeFilePos();
    int32_t mp3CorrectResumeFilePos();
    int32_t wavCorrectResumeFilePos();
    uint8_t determineCodec(uint8_t presumed_codec);
    bool getInfo();
    void trim(char* str);
    bool startsWith(const char* base, const char* str);
    int indexOf(const char* base, const char* str, int startIndex = 0);
    int indexOf(const char* base, char ch, int startIndex = 0);
    int specialIndexOf(uint8_t* base, const char* str, int baselen, bool exact = false);
    int32_t min3(int32_t a, int32_t b, int32_t c);
    uint64_t bigEndian(uint8_t* base, uint8_t numBytes, uint8_t shiftLeft = 8);
    bool b64encode(const char* source, uint16_t sourceLength, char* dest);
    void vectorClearAndShrink(std::vector<ps_ptr<char>>& vec);
    void dequeClearAndShrink(std::deque<ps_ptr<char>>& deq);
    uint32_t simpleHash(const char* str);
    ps_ptr<char> urlencode(const char* str, bool spacesOnly);
    audiolib::BiquadCoeffs makeButterworthLPF_Q31(float fs);

  private:
    enum : int {
        APLL_AUTO = -1,
        APLL_ENABLE = 1,
        APLL_DISABLE = 0
    };
    enum : int {
        EXTERNAL_I2S = 0,
        INTERNAL_DAC = 1,
        INTERNAL_PDM = 2
    };
    enum : int {
        FORMAT_NONE = 0,
        FORMAT_M3U = 1,
        FORMAT_PLS = 2,
        FORMAT_ASX = 3,
        FORMAT_M3U8 = 4
    }; // Playlist formats.
    const char* m_plsFmtStr[5] = {"NONE", "M3U", "PLS", "ASX", "M3U8"}; ///< Playlist format as text.
    enum : int {
        AUDIO_NONE,
        HTTP_RESPONSE_HEADER,
        HTTP_RANGE_HEADER,
        AUDIO_DATA,
        AUDIO_LOCALFILE,
        AUDIO_PLAYLISTINIT,
        AUDIO_PLAYLISTHEADER,
        AUDIO_PLAYLISTDATA
    };
    const char* m_dataModeStr[8] = {"AUDIO_NONE",      "HTTP_RESPONSE_HEADER", "HTTP_RANGE_HEADER",    "AUDIO_DATA",
                                  "AUDIO_LOCALFILE", "AUDIO_PLAYLISTINIT",   "AUDIO_PLAYLISTHEADER", "AUDIO_PLAYLISTDATA"};
    enum : int {
        FLAC_BEGIN = 0,
        FLAC_MAGIC = 1,
        FLAC_MBH = 2,
        FLAC_SINFO = 3,
        FLAC_PADDING = 4,
        FLAC_APP = 5,
        FLAC_SEEK = 6,
        FLAC_VORBIS = 7,
        FLAC_CUESHEET = 8,
        FLAC_PICTURE = 9,
        FLAC_OKAY = 100
    };
    enum : int {
        MP3_BEGIN = 0,
        MP3_ID3HEADER,
        MP3_NEXTID3,
        MP3_EXTHEADER,
        MP3_ID3FRAME,
        MP3_FRAMESIZE,
        MP3_SKIP,
        MP3_TAG,
        MP3_SYLT,
        MP3_ID3V22,
        MP3_LASTFRAMES,
        MP3_XING,
        MP3_OKAY = 100
    };
    enum : int {
        M4A_BEGIN = 0,
        M4A_FTYP = 1,
        M4A_CHK = 2,
        M4A_MOOV = 3,
        M4A_FREE = 4,
        M4A_TRAK = 5,
        M4A_MDAT = 6,
        M4A_ILST = 7,
        M4A_MP4A = 8,
        M4A_ESDS = 9,
        M4A_MDIA = 10,
        M4A_MINF = 11,
        M4A_STBL = 12,
        M4A_STSD = 13,
        M4A_UDTA = 14,
        M4A_STSZ = 15,
        M4A_META = 16,
        M4A_MDHD = 17,
        M4A_CHPL = 18,
        M4A_AMRDY = 99,
        M4A_OKAY = 100,
    };
    enum : int {
        CODEC_NONE = 0,
        CODEC_WAV = 1,
        CODEC_MP3 = 2,
        CODEC_AAC = 3,
        CODEC_M4A = 4,
        CODEC_FLAC = 5,
        CODEC_OPUS = 6,
        CODEC_VORBIS = 7,
        CODEC_OGG = 8
    };
    const char* m_codecName[10] = {"unknown", "WAV", "MP3", "AAC", "M4A", "FLAC", "OPUS", "VORBIS", "OGG"};
    enum : int {
        ST_NONE = 0,
        ST_WEBFILE = 1,
        ST_WEBSTREAM = 2
    };
    const char* m_streamTypeStr[3] = {"NONE", "WEBFILE", "WEBSTREAM"};
    typedef enum {
        LEFTCHANNEL = 0,
        RIGHTCHANNEL = 1
    } SampleIndex;
    typedef enum {
        LOWSHELF = 0,
        PEAKINGEQ = 1,
        HIFGSHELF = 2
    } FilterType;

  private:
    typedef struct _filter {
        float a0;
        float a1;
        float a2;
        float b1;
        float b2;
    } filter_t;

    typedef struct _pis_array {
        int number;
        int pids[4];
    } pid_array;

  private:
    FILE* m_audiofile = nullptr;   ///< Open local file.
    ps_ptr<char> m_audioFilePath;  ///< Open file path, not retained by FILE*.
    TcpSocket m_tcpSocket;         ///< Unencrypted connection.
    TlsSocket m_tlsSocket;         ///< Encrypted connection.
    NetSocket* m_client = nullptr; ///< Active connection.
    AudioBuffer m_inBuff;          ///< Ring buffer between source and decoder.
    std::mutex m_mutexInfo;        ///< Protects event delivery.

    SemaphoreHandle_t m_mutexPlayAudioData;
    SemaphoreHandle_t m_mutexAudioTask;
    SemaphoreHandle_t m_mutexAudioTaskIsDecoding;
    SemaphoreHandle_t m_mutexFileIo; ///< Serializes read-ahead with seeks, source switches and closing of m_audiofile.
    TaskHandle_t m_audioTaskHandle = nullptr;
    TaskHandle_t m_fileReaderHandle = nullptr;    ///< Local-file reader task, created with the audio task.
    std::atomic<bool> m_fileReaderEnabled{false}; ///< The reader task owns local-file refills. Changed only under m_mutexFileIo.

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"

    i2s_chan_handle_t m_i2sTxHandle = {};
    i2s_chan_config_t m_i2sChanCfg = {}; ///< I2S channel configuration.
    i2s_std_config_t m_i2sStdCfg = {};   ///< I2S driver configuration.

#pragma GCC diagnostic pop

    std::vector<ps_ptr<char>> m_playlistContent; ///< M3U8 playlist response lines.
    std::vector<ps_ptr<char>> m_playlistURL;     ///< Stream URLs from the M3U8 playlist.
    std::deque<ps_ptr<char>> m_linesWithURL;     ///< Subset of m_playlistContent with URL and MediaSequenceNumber.
    std::vector<ps_ptr<char>> m_linesWithEXTINF; ///< Subset of m_playlistContent with duration and metadata.
    std::vector<ps_ptr<char>> m_syltLines;       ///< SYLT line table.
    std::vector<uint32_t> m_syltTimeStamp;       ///< SYLT time table.

    static const uint8_t TS_PACKET_SIZE = 188; ///< TS packet size in bytes.
    static const uint8_t TS_HEADER_SIZE = 4;   ///< TS packet-header size in bytes.

    std::unique_ptr<Decoder> m_decoder = {};
    ps_ptr<int32_t> m_outBuff;      ///< Interleaved left/right output buffer.
    ps_ptr<int32_t> m_effectBuffer; ///< Mixer buffer after resampling and AAC queue, allocated only on registration.
    AudioOutputMixer m_outputMixer;
    bool m_outputAttempted = false;  ///< Prevents inserting silence while music output is pending.
    ps_ptr<int32_t> m_resamplesBuff; ///< Interleaved left/right resampler buffer.
    size_t m_aacPcmTarget = 0;       ///< AAC radio target reserve in source-rate PCM frames.
    size_t m_aacPcmRead = 0;         ///< Read position in the resampler buffer used as a PCM ring.
    size_t m_aacPcmFrames = 0;       ///< Prepared stereo frames in the ring.
    size_t m_aacWarmupFrames = 0;    ///< Frames left before switching to the smaller steady-state reserve.
    bool m_aacPcmReady = false;      ///< Startup reserve reached.
    ps_ptr<char> m_metadataBuff;     ///< ICY metadata, at most 16 * 256 + 1 bytes.
    ps_ptr<char> m_httpRespHdrBuff;  ///< HTTP response header.
    ps_ptr<char> m_ibuff;            ///< Event-formatting text buffer.
    ps_ptr<char> m_lastHost;         ///< Last requested stream URL.
    ps_ptr<char> m_currentHost;      ///< Current URL, possibly changed by redirects or playlists.
    ps_ptr<char> m_m3u8Host;
    ps_ptr<char> m_speechtxt;   ///< Speech text.
    ps_ptr<char> m_streamTitle; ///< Last reported StreamTitle.
    ps_ptr<char> m_streamURL;   ///< Last reported StreamURL.
    ps_ptr<char> m_playlistBuff;
    VolumeCurveFn m_volumeCurve = nullptr;

    const uint16_t m_plsBuffEntryLen = 256;  ///< Length of an entry in m_playlistBuff.
    int m_LFcount = 0;                       ///< Line-break counter detecting the header end.
    uint32_t m_avrBitrate = 0;               ///< Average bitrate, continuously updated for VBR.
    uint32_t m_nominalBitrate = 0;           ///< Bitrate from the header.
    uint32_t m_audioFilePosition = 0;        ///< Current position counting every byte read.
    uint32_t m_audioDataReadPtr = 0;         ///< Read position used by playAudioData().
    uint32_t m_audioFileSize = 0;            ///< Local or web file size.
    int m_readbytes = 0;                     ///< Bytes read.
    uint32_t m_metacount = 0;                ///< Bytes until the next metadata block.
    int m_controlCounter = 0;                ///< Header-parser state counter.
    uint8_t m_timeoutCounter = 0;            ///< Timeout counter.
    uint8_t m_bitsPerSample = 16;            ///< Bits per sample.
    uint8_t m_channels = 2;                  ///< Channel count.
    uint8_t m_playlistFormat = 0;            ///< Playlist format: M3U, PLS, ASX or M3U8.
    uint8_t m_codec = CODEC_NONE;            ///< Active codec.
    uint8_t m_m3u8Codec = CODEC_AAC;         ///< M3U8 stream codec.
    uint8_t m_expectedCodec = CODEC_NONE;    ///< Codec expected from the URL extension in connecttohost().
    uint8_t m_expectedPlsFmt = FORMAT_NONE;  ///< Playlist format expected from the URL extension in connecttohost().
    uint8_t m_streamType = ST_NONE;          ///< Web file or web stream.
    uint8_t m_ID3Size = 0;                   ///< ID3 frame length excluding its header.
    uint8_t m_audioTaskCoreId = 0;           ///< Core running the audio task.
    uint8_t m_m4aObjectType = 0;             ///< Set in readM4aHeader().
    uint8_t m_m4aChConfig = 0;               ///< Set in readM4aHeader().
    uint16_t m_m4aSampleRate = 0;            ///< Set in readM4aHeader().
    int16_t m_validSamples = 0;              ///< Stereo frames still pending output.
    bool m_blockPrepared = false;            ///< Output block has been processed, even if I2S has accepted no frame yet.
    int16_t m_curSample = 0;                 ///< Current sample position in the output buffer.
    uint16_t m_dataMode = 0;                 ///< Processing state machine state.
    uint16_t m_streamTitleHash = 0;          ///< Last-title hash suppressing duplicates.
    uint16_t m_timeoutMs = 250;              ///< Unencrypted connection timeout.
    uint16_t m_timeoutMsSsl = 2700;          ///< Encrypted connection timeout.
    uint32_t m_metaint = 0;                  ///< Payload bytes between metadata blocks.
    uint32_t m_chunkcount = 0;               ///< Chunked-transfer counter.
    uint32_t m_t0 = 0;                       ///< Timestamp for short waits.
    uint32_t m_bytesNotConsumed = 0;         ///< Images or other attachments in the stream.
    uint64_t m_lastGranulePosition = 0;      ///< Used for Opus/Vorbis duration calculation.
    int32_t m_resumeFilePos = -1;            ///< Pending seek target in bytes, -1 when none.
    int32_t m_fileStartTime = -1;            ///< Start time, set in connecttoFS().
    uint16_t m_m3u8TargetDuration = 10;      ///< M3U8 target segment duration in seconds.
    uint32_t m_stszNumEntries = 0;           ///< Number of stsz atom entries.
    uint32_t m_stszPosition = 0;             ///< File position of the stsz atom.
    uint32_t m_haveNewFilePos = 0;           ///< File position reached by the last seek, consumed by calculateAudioTime().
    bool m_fAltUserAgent = false;            ///< Send an alternate User-Agent.
    bool m_fI2sInit = false;                 ///< I2S channel configured.
    bool m_fUnsync = false;                  ///< ID3 unsynchronization flag, not used.
    bool m_fExthdr = false;                  ///< ID3 tag has an extended header.
    bool m_fSsl = false;                     ///< Encrypted connection active.
    bool m_fRunning = false;                 ///< Playback enabled, cleared on pause or stop.
    bool m_fFirstCall = false;               ///< Initial state for processWebStream() and processLocalFile().
    bool m_fFirstLoop = false;               ///< Initial state for loop().
    bool m_fFirstPlayCall = false;           ///< Initial state for playAudioData().
    bool m_fID3v1TagFound = false;           ///< ID3v1 tag found.
    bool m_fChunked = false;                 ///< Station uses chunked transfer.
    bool m_fFirstMetaByte = false;           ///< First byte of a metadata block.
    bool m_fPlaying = false;                 ///< Valid stream detected, frames are being decoded.
    bool m_fTts = false;                     ///< Speech playback active.
    bool m_fOgg = false;                     ///< OGG stream.
    bool m_fForceMono = false;               ///< Mix both channels.
    bool m_fSwapChannels = false;            ///< Swap left/right before output.
    uint8_t m_stereoWidthPct = 100;          ///< Stereo width percentage, 100 leaves the signal unchanged.
    bool m_fRtsp = false;                    ///< Transport-stream path selected for an M3U8 stream.
    bool m_fM3u8Data = false;                ///< M3U8 data is being processed.
    bool m_fContinue = false;                ///< Next M3U8 segment is available.
    bool m_fTs = true;                       ///< Transport stream.
    bool m_fM4aID3DataAreRead = false;       ///< M4A metadata already read.
    bool m_fPsramFound = false;              ///< PSRAM availability detected during output initialization.
    bool m_fTimeout = false;                 ///< Timeout elapsed.
    bool m_fAudioTaskIsRunning = false;      ///< Audio task running.
    bool m_fAllDataReceived = false;         ///< Source completely read.
    bool m_fStream = false;                  ///< Stream ready for output.
    bool m_fRebuffering = false;             ///< Web-stream reserve exhausted, wait for the initial refill threshold.
    bool m_fDecodeReady = false;             ///< Decoder input available.
    bool m_fEof = false;                     ///< End of file or stream.
    bool m_fLockInBuffer = false;            ///< Locks the input buffer during reconfiguration.
    bool m_fAudioTaskIsDecoding = false;     ///< Audio task currently decoding.
    bool m_fAcceptRanges = false;            ///< Server supports range requests.
    bool m_fResetM3u8Codec = true;           ///< Redetect the M3U8 stream codec.
    bool m_fConnectionClose = false;         ///< Server closes the connection, set in parseHttpResponseHeader().
    bool m_fI2sChannelEnabled = false;       ///< I2S channel enabled.
    std::atomic<uint32_t> m_i2sUnderruns{0}; ///< I2S TX notification-queue overflows, see getI2sUnderruns().
#if AUDIO_LITE_TIMING
    struct TimingCounters {
        std::atomic<uint32_t> writeCalls{0};
        std::atomic<uint32_t> writeFrames{0};
        std::atomic<uint32_t> writeTimeouts{0};
        std::atomic<uint32_t> writeZero{0};
        std::atomic<uint32_t> writeMaxUs{0};
        std::atomic<uint32_t> writeGapMaxUs{0};
        std::atomic<uint32_t> decodeCalls{0};
        std::atomic<uint32_t> decodeTotalUs{0};
        std::atomic<uint32_t> decodeMaxUs{0};
        std::atomic<uint32_t> prepareCalls{0};
        std::atomic<uint32_t> prepareTotalUs{0};
        std::atomic<uint32_t> prepareMaxUs{0};
    } m_timing;
    int64_t m_timingLastWriteEndUs = 0; ///< Used exclusively by the audio task.
#endif
#if AUDIO_LITE_DIAG
    uint32_t m_diagDecOk = 0;                   ///< Successful decode() calls since the last diagnostic line.
    uint32_t m_diagDecFail = 0;                 ///< decode() errors since the last diagnostic line.
    uint32_t m_diagDecMore = 0;                 ///< decode() requested more input.
    uint32_t m_diagI2sBytes = 0;                ///< Bytes submitted to I2S.
    uint32_t m_diagI2sTimeout = 0;              ///< i2s_channel_write timeouts.
    std::atomic<uint32_t> m_diagReaderReads{0}; ///< Reader-task reads since the last diagnostic line.
    std::atomic<uint32_t> m_diagReaderBytes{0}; ///< Bytes read by the reader task.
    std::atomic<uint32_t> m_diagReaderUs{0};    ///< Wall time spent in reader-task reads.
    std::atomic<uint32_t> m_diagReaderMaxUs{0}; ///< Longest reader-task read.
#endif
    uint32_t m_audioFileDuration = 0;  ///< Total duration in seconds.
    uint32_t m_audioCurrentTime = 0;   ///< Playback time in seconds.
    uint32_t m_audioDataStart = 0;     ///< Audio payload offset in bytes.
    OutputSR_t m_outputSr = SR_ORIGIN; ///< Output sample rate.
    size_t m_audioDataSize = 0;        ///< Audio payload size.
    size_t m_ibuffSize = 0;            ///< Event-formatting buffer size.
    size_t m_i2sBytesWritten = 0;      ///< Bytes reported by i2s_channel_write, not used here.

    pid_array m_pidsOfPMT;
    int16_t m_pidOfAAC;
    uint8_t m_packetBuff[TS_PACKET_SIZE];
    int16_t m_pesDataLength = 0;

    // State blocks from audiolib_structs.hpp.
    audiolib::ID3Hdr_t m_ID3Hdr;
    audiolib::pwsHLS_t m_pwsHLS;
    audiolib::pplM3u8_t m_pplM3U8;
    audiolib::m4aHdr_t m_m4aHdr;
    audiolib::plCh_t m_plCh;
    audiolib::lVar_t m_lVar;
    audiolib::prlf_t m_prlf;
    audiolib::cat_t m_cat;
    audiolib::xing_t m_xing;
    audiolib::ifCh_t m_ifCh;
    audiolib::tspp_t m_tspp;
    audiolib::pwst_t m_pwst;
    audiolib::gchs_t m_gchs;
    audiolib::pwf_t m_pwf;
    audiolib::pad_t m_pad;
    audiolib::sbyt_t m_sbyt;
    audiolib::rmet_t m_rmet;
    audiolib::pwsts_t m_pwsst;
    audiolib::rwh_t m_rwh;
    audiolib::rflh_t m_rflh;
    audiolib::phreh_t m_phreh;
    audiolib::phrah_t m_phrah;
    audiolib::sdet_t m_sdet;
    audiolib::fnsy_t m_fnsy;
    audiolib::audioItems_t m_audioItems;
    audiolib::vu_items_t m_vuItems;
    audiolib::fft_items_t m_fftItems;
    audiolib::i2s_items_t m_i2sItems;
    audiolib::resampler_t m_resampler;
    audiolib::info_queue_t m_infoQueue;
    audiolib::icy_items_t m_icyItems;

    // ===================================================================
    // Event queue and logging.
    // ===================================================================
  public:
    template <typename... Args> static bool info(Audio& instance, event_t e, const char* fmt, Args&&... args) {
        std::lock_guard<std::mutex> lock(instance.m_mutexInfo);
        if (!fmt)
            return false;
        if (!audio_info_callback)
            return false;

        ps_ptr<char> result;
        result.assignf(fmt, std::forward<Args>(args)...);
        if (!result.get())
            return false;

        auto extract_last_number = [](std::string_view s) -> std::optional<int32_t> {
            auto is_space = [](char c) {
                return std::isspace(static_cast<unsigned char>(c));
            };
            auto is_digit = [](char c) {
                return std::isdigit(static_cast<unsigned char>(c));
            };

            auto it = s.end();
            // Skip trailing whitespace.
            while (it != s.begin() && is_space(*(it - 1))) {
                --it;
            }
            auto end = it;
            // Collect digits backward.
            while (it != s.begin() && is_digit(*(it - 1))) {
                --it;
            }
            // Optional sign.
            if (it != s.begin()) {
                char c = *(it - 1);
                if (c == '+' || c == '-') {
                    --it;
                }
            }

            if (it == end) {
                return std::nullopt;
            }
            // Require whitespace before the number so it is not part of a word.
            if (it != s.begin() && !is_space(*(it - 1))) {
                return std::nullopt;
            }
            int32_t value{};
            auto [ptr, ec] = std::from_chars(it, end, value);

            // Accept only a fully parsed number.
            if (ec == std::errc{} && ptr == end) {
                return value;
            }
            return std::nullopt;
        };

        std::vector<uint32_t> v;
        v.push_back(0);
        instance.m_infoQueue.msg.emplace_front(result);
        instance.m_infoQueue.s.emplace_front(EVENT_STR[e]);
        instance.m_infoQueue.arg1.emplace_front(extract_last_number(result.c_get()).value_or(0));
        instance.m_infoQueue.arg2.emplace_front(0);
        instance.m_infoQueue.vec.emplace_front(v);
        instance.m_infoQueue.e.emplace_front((uint8_t)e);
        result.reset();
        return true;
    }

    static bool info(Audio& instance, event_t e, std::vector<uint32_t>& v) {
        if (!audio_info_callback)
            return false;
        std::lock_guard<std::mutex> lock(instance.m_mutexInfo);
        ps_ptr<char> apic;
        apic.assignf("APIC found at pos {}", v[0]);
        instance.m_infoQueue.msg.emplace_front(apic);
        instance.m_infoQueue.s.emplace_front(EVENT_STR[e]);
        instance.m_infoQueue.arg1.emplace_front(0);
        instance.m_infoQueue.arg2.emplace_front(0);
        instance.m_infoQueue.vec.emplace_front(v);
        instance.m_infoQueue.e.emplace_front((uint8_t)e);
        return true;
    }

    template <typename... Args> static void AUDIO_LOG_IMPL(uint8_t level, const char* path, int line, const char* func, const char* fmt, Args&&... args) {

#define ANSI_ESC_RESET "\033[0m"
#define ANSI_ESC_BLACK "\033[30m"
#define ANSI_ESC_RED "\033[31m"
#define ANSI_ESC_GREEN "\033[32m"
#define ANSI_ESC_YELLOW "\033[33m"
#define ANSI_ESC_BLUE "\033[34m"
#define ANSI_ESC_MAGENTA "\033[35m"
#define ANSI_ESC_CYAN "\033[36m"
#define ANSI_ESC_WHITE "\033[37m"

        // Exit before allocating. Otherwise each log call allocates PSRAM and formats text only to discard it, repeatedly in the audio task. Errors (1) and warnings (2) always pass this filter, with runtime filtering handled separately.
        if (level >= 3) {
            const int needed = (level == 5) ? 4 : (int)level;
            if (CORE_DEBUG_LEVEL < needed)
                return;
        }

        ps_ptr<char> logStr = path;
        while (logStr.contains("/")) {
            logStr.remove_before('/', false);
        }
        logStr.appendf(":{} {}] ", line, func ? func : "");
        logStr.insert("[", 0);

        if (level == 1)
            logStr.append(ANSI_ESC_RED);
        else if (level == 2)
            logStr.append(ANSI_ESC_YELLOW);
        else if (level == 3)
            logStr.append(ANSI_ESC_GREEN);
        else if (level == 4)
            logStr.append(ANSI_ESC_CYAN);
        else
            logStr.append(ANSI_ESC_WHITE);

        int add_len = std::snprintf(nullptr, 0, fmt, std::forward<Args>(args)...);
        if (add_len > 0) {
            logStr.appendf(fmt, std::forward<Args>(args)...);
        }
        logStr.append(ANSI_ESC_RESET);

        msg_t msg;
        msg.msg = logStr.get();
        const char* tag[7] = {"", "LOGE", "LOGW", "LOGI", "LOGD", "LOGV", ""};
        msg.s = tag[level];
        msg.e = evt_log;

        // Errors and warnings also go to serial via printf. The prebuilt framework uses CONFIG_LOG_MAXIMUM_LEVEL=1, which compiles out ESP_LOGW. Otherwise a host discarding evt_log would miss library diagnostics.
        if (level == 1)
            printf("E audio-lite %s\n", logStr.c_get());
        else if (level == 2)
            printf("W audio-lite %s\n", logStr.c_get());

        if (audio_info_callback)
            audio_info_callback(msg);
        else {
            if (level == 3)
                ESP_LOGI(AUDIO_LOG_TAG, "%s", logStr.c_get());
            else if (level == 4)
                ESP_LOGD(AUDIO_LOG_TAG, "%s", logStr.c_get());
            else if (level >= 5)
                ESP_LOGV(AUDIO_LOG_TAG, "%s", logStr.c_get());
        }
        logStr.reset();
    }

// Log-call shorthand.
#define AUDIO_LOG_ERROR(fmt, ...) AUDIO_LOG_IMPL(1, __FILE__, __LINE__, __func__, fmt, ##__VA_ARGS__)
#define AUDIO_LOG_WARN(fmt, ...) AUDIO_LOG_IMPL(2, __FILE__, __LINE__, __func__, fmt, ##__VA_ARGS__)
#define AUDIO_LOG_INFO(fmt, ...) AUDIO_LOG_IMPL(3, __FILE__, __LINE__, __func__, fmt, ##__VA_ARGS__)
#define AUDIO_LOG_DEBUG(fmt, ...) AUDIO_LOG_IMPL(4, __FILE__, __LINE__, __func__, fmt, ##__VA_ARGS__)
};

// ===================================================================
// Visualizer hook.
// ===================================================================

/**
 * @brief Observes source-rate PCM before volume, EQ and output buffering.
 * @param outBuff Interleaved stereo samples, signed 32-bit per channel.
 * @param validSamples Number of valid stereo frames, not scalar samples.
 * @param continueI2S Set false to discard this music block.
 * Every application must define this function, even as a no-op. No weak default is supplied, so the linker requires an application definition independently of archive order and LTO. It runs once when preparing each new music block, not on every partial-write retry.
 * Samples represent program level. To obtain speaker level, multiply by the application's volume setting.
 * @warning Audio-task context. Do not block, log, allocate or call playback controls. Copy only bounded data into preallocated application storage.
 */
void audio_visualizer_process_i2s(int32_t *outBuff, int16_t validSamples, bool *continueI2S);

/**
 * @brief Processes new source-rate music blocks after volume/EQ/mono/channel swapping and before resampling or AAC queuing.
 * A weak no-op definition is provided. An ordinary application definition overrides it. The optional AudioOutputEffect instead runs later at the actual I2S output rate.
 * @param outBuff Interleaved stereo frames, signed int32_t, full scale INT32_MAX.
 * @param validSamples Number of stereo frames.
 * @param sampleRate Source sample rate in Hz.
 * @warning Audio-task context, once per new block. Do not allocate, log, block or call playback controls.
 */
void audio_output_process_i2s(int32_t *outBuff, int16_t validSamples, uint32_t sampleRate);

#endif // AUDIO_LITE_AUDIO_H
