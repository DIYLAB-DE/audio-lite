#ifndef AUDIO_LITE_OUTPUT_MIXER_H
#define AUDIO_LITE_OUTPUT_MIXER_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

/**
 * @brief Optional effect at the final PCM output. All callbacks run in the audio task.
 * Use preallocated state. Do not block, log, allocate or invoke playback controls in these methods. Synchronize effect requests from other tasks separately.
 */
class AudioOutputEffect
{
public:
    virtual ~AudioOutputEffect() = default;
    /**
     * @brief Reports an active or newly requested effect. Must not block or allocate.
     */
    virtual bool active() const = 0;
    /**
     * @brief Mixes into a copy without advancing effect time.
     * @param samples Interleaved signed 32-bit stereo work buffer.
     * @param frames Number of stereo frames.
     * @param rate Actual I2S sample rate in Hz.
     * @param leftGain Left output gain, zero at muted/zero volume.
     * @param rightGain Right output gain.
     * A retry may render the same frames again. Do not commit playback progress here.
     */
    virtual void render(int32_t *samples, size_t frames, uint32_t rate, float leftGain, float rightGain) = 0;
    /**
     * @brief Commits only frames actually accepted by I2S.
     * @param frames Accepted stereo-frame count, possibly zero.
     * @param rate Actual I2S sample rate in Hz.
     */
    virtual void advance(size_t frames, uint32_t rate) = 0;
};

/**
 * @brief Mixes after music buffering without modifying source or pending samples.
 */
class AudioOutputMixer
{
public:
    static constexpr size_t BLOCK_FRAMES = 256;
    /**
     * @brief Attaches an effect and persistent stereo work buffer before task startup.
     */
    void begin(AudioOutputEffect *effect, int32_t *buffer) { m_effect = effect; m_buffer = buffer; }
    /**
     * @brief Reports pending effect work even without a music source.
     */
    bool active() const { return m_effect && m_buffer && m_effect->active(); }
    /**
     * @brief Writes small mixed PCM blocks. nullptr input means effect-only silence. Writer returns accepted frames.
     */
    template<class Writer>
    size_t write(const int32_t *input, size_t frames, uint32_t rate, float leftGain, float rightGain, Writer writer)
    {
        size_t done = 0;
        while (done < frames)
        {
            if (!active())
                return input ? done + writer(input + 2 * done, frames - done) : done;
            const size_t count = std::min(frames - done, BLOCK_FRAMES);
            if (input) std::memcpy(m_buffer, input + 2 * done, count * 2 * sizeof(int32_t));
            else std::memset(m_buffer, 0, count * 2 * sizeof(int32_t));
            m_effect->render(m_buffer, count, rate, leftGain, rightGain);
            const size_t written = std::min(count, writer(m_buffer, count));
            m_effect->advance(written, rate);
            done += written;
            if (written < count) break;
        }
        return done;
    }

private:
    AudioOutputEffect *m_effect = nullptr;
    int32_t *m_buffer = nullptr;
};

#endif
