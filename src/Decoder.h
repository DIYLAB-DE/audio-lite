#ifndef AUDIO_LITE_DECODER_H
#define AUDIO_LITE_DECODER_H

/**
 * @file Decoder.h
 * @brief Common interface implemented by supported codecs.
 * Audio creates the appropriate implementation once the source format is known.
 */

#include <cstdint>
#include <vector>

class Audio;

// ===================================================================
// Decoder
// ===================================================================

/**
 * @brief Abstract encoded-frame to PCM decoder.
 * Typical sequence: init(), findSyncWord()/decode(), then clear() on a seek or reset. Implementations retain their owning Audio instance for event reporting.
 */
class Decoder
{
public:
    virtual ~Decoder() = default;

    Decoder(const Decoder &) = delete;
    Decoder &operator=(const Decoder &) = delete;
    Decoder(Decoder &&) = delete;
    Decoder &operator=(Decoder &&) = delete;

    // ===================================================================
    // Lifecycle.
    // ===================================================================

    /**
     * @brief Allocates decoder work buffers before decoding.
     * @return true on success.
     */
    virtual bool init() = 0;

    /**
     * @brief Releases decoder work buffers.
     */
    virtual void clear() = 0;

    /**
     * @brief Resets decoder state while retaining work buffers.
     * Used after seeking so decoding does not resume in a partially consumed frame.
     */
    virtual void reset() = 0;

    /**
     * @brief Reports decoder readiness.
     * @return true after successful initialization with valid buffers.
     */
    virtual bool isValid() = 0;

    // ===================================================================
    // Frame search and decoding.
    // ===================================================================

    /**
     * @brief Finds the next frame start.
     * @param buf Input buffer to inspect.
     * @param nBytes Available bytes.
     * @return Offset of the next frame, or a negative value if none is found.
     * The caller discards preceding bytes.
     */
    virtual int32_t findSyncWord(uint8_t *buf, int32_t nBytes) = 0;

    /**
     * @brief Decodes input or drains pending frame output.
     * @param inbuf Encoded input at the frame start.
     * @param bytesLeft Available input bytes, reduced by bytes consumed.
     * @param outbuf1 Destination PCM buffer.
     * @return Decoder-specific result. Zero normally indicates success, negative values errors, and some positive values request more input.
     * Query getOutputSamples() for produced samples. A decoder may produce output without consuming more input.
     */
    virtual int32_t decode(uint8_t *inbuf, int32_t *bytesLeft, int32_t *outbuf1) = 0;

    /**
     * @brief Returns samples produced by the last decode call.
     * @return Scalar sample count across all channels, not stereo frames.
     */
    virtual uint32_t getOutputSamples() = 0;

    // ===================================================================
    // Format information.
    // ===================================================================

    /**
     * @brief Returns channel count.
     * @return One for mono or two for stereo.
     */
    virtual uint8_t getChannels() = 0;

    /**
     * @brief Returns source sample rate.
     * @return Rate in Hz.
     */
    virtual uint32_t getSampleRate() = 0;

    /**
     * @brief Returns source bit depth.
     * @return Bits per sample.
     */
    virtual uint8_t getBitsPerSample() = 0;

    /**
     * @brief Returns decoder-reported bitrate.
     * @return Bits per second.
     * Audio::getBitRate() maintains its own nominal or averaged bitrate rather than using this method.
     */
    virtual uint32_t getBitRate() = 0;

    /**
     * @brief Returns the first audio payload offset.
     * @return Byte offset past headers and metadata such as ID3.
     */
    virtual uint32_t getAudioDataStart() = 0;

    /**
     * @brief Returns decoder-reported duration.
     * @return Seconds, or zero if unavailable.
     */
    virtual uint32_t getAudioFileDuration() = 0;

    /**
     * @brief Supplies format information obtained from a container.
     * @param param1 Channels, or AAC channel configuration.
     * @param param2 Sample rate in Hz.
     * @param param3 Bits per sample, unused for AAC.
     * @param param4 Total samples, or AAC object type.
     * @param param5 Payload bytes, unused for AAC.
     * Used when frames lack complete format information, for example WAV and M4A.
     */
    virtual void setRawBlockParams(uint8_t param1, uint32_t param2, uint8_t param3, uint32_t param4, uint32_t param5) = 0;

    // ===================================================================
    // Metadata.
    // ===================================================================

    /**
     * @brief Returns the latest embedded stream title.
     * @return Text or nullptr.
     * @warning Decoder-owned, valid only until the next decode call.
     */
    virtual const char *getStreamTitle() = 0;

    /**
     * @brief Returns embedded-image locations.
     * @return Alternating position/length pairs, empty if absent.
     */
    virtual std::vector<uint32_t> getMetadataBlockPicture() = 0;

    // ===================================================================
    // Codec-specific information.
    // ===================================================================

    /**
     * @brief Returns the decoder name.
     * @return Short diagnostic name.
     */
    virtual const char *whoIsIt() = 0;

    /**
     * @brief Returns the first codec-specific description.
     * @return Text or nullptr.
     * Forwarded as evt_info. Check for nullptr before reading.
     */
    virtual const char *arg1() = 0;

    /**
     * @brief Returns the second codec-specific description.
     * @return Text or nullptr, for example the detected AAC variant.
     */
    virtual const char *arg2() = 0;

    /**
     * @brief Returns the first codec-specific numeric detail.
     * @return Value or zero. For AAC, nonzero indicates Parametric Stereo.
     */
    virtual int32_t val1() = 0;

    /**
     * @brief Returns the second codec-specific numeric detail.
     * @return Value or zero. For AAC, nonzero indicates Spectral Band Replication.
     */
    virtual int32_t val2() = 0;

protected:
    /**
     * @brief Creates a decoder associated with its owner.
     * @param audioRef Owning Audio instance.
     */
    explicit Decoder(Audio &audioRef) : audio(audioRef) {}

    Audio &audio; ///< Owning Audio instance used for event reporting.

private:
    Decoder() = delete;
};

#endif // AUDIO_LITE_DECODER_H
