#ifndef AUDIO_LITE_AUDIOBUFFER_H
#define AUDIO_LITE_AUDIOBUFFER_H

/**
 * @file AudioBuffer.h
 * @brief Ring buffer between the encoded-byte source and decoder.
 */

#include "psram_unique_ptr.hpp"

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <cstddef>
#include <cstdint>

// ===================================================================
// AudioBuffer
// ===================================================================

/**
 * @brief PSRAM ring buffer providing contiguous input blocks to the decoder.
 * A reserve region after the main region makes wraparound blocks contiguous. Pointer updates are protected by a semaphore, but data access must respect the reported readable/writable bounds.
 * Writer sequence: writeSpace(), write through getWritePtr(), bytesWritten(). Reader sequence: readSpace(), consume getReadPtr(), bytesWasRead().
 */
class AudioBuffer
{
public:
    /**
     * @brief Sets capacities without allocating storage.
     */
    AudioBuffer();

    /**
     * @brief Releases the semaphore. The owned PSRAM storage is released with its member.
     */
    ~AudioBuffer();

    AudioBuffer(const AudioBuffer &) = delete;
    AudioBuffer &operator=(const AudioBuffer &) = delete;
    AudioBuffer(AudioBuffer &&) = delete;
    AudioBuffer &operator=(AudioBuffer &&) = delete;

    /**
     * @brief Allocates PSRAM storage and initializes pointers.
     * @return Main-region capacity in bytes, or zero on allocation failure.
     * Repeated calls reuse existing storage.
     */
    size_t init();

    /**
     * @brief Reports successful buffer allocation.
     * @return true after a successful init().
     */
    bool isInitialized() { return m_init; }

    /**
     * @brief Returns main-region capacity.
     * @return Capacity in bytes.
     */
    size_t getBufsize();

    /**
     * @brief Returns the decoder's largest contiguous input request.
     * @return Block size in bytes.
     */
    size_t getMaxBlockSize();

    /**
     * @brief Sets the maximum decoder block size.
     * @param mbs Block size in bytes.
     * Stored for getMaxBlockSize() only. The buffer itself does not limit readSpace() by it.
     */
    void setMaxBlocksize(uint32_t mbs);

    /**
     * @brief Returns total free space.
     * @return Number of writable bytes.
     */
    size_t freeSpace();

    /**
     * @brief Returns contiguous writable space at the write pointer.
     * @return Number of bytes writable without wrapping.
     */
    size_t writeSpace();

    /**
     * @brief Returns occupied space.
     * @return Occupied bytes.
     */
    size_t bufferFilled();

    /**
     * @brief Returns contiguous readable space at the read pointer.
     * @return Number of bytes readable without wrapping.
     */
    size_t readSpace();

    /**
     * @brief Advances the write pointer.
     * @param bw Bytes written, no greater than the preceding writeSpace() result.
     */
    void bytesWritten(size_t bw);

    /**
     * @brief Advances the read pointer.
     * @param br Bytes consumed, no greater than the preceding readSpace() result.
     */
    void bytesWasRead(size_t br);

    /**
     * @brief Returns the current write pointer.
     * @return Address of the next writable byte.
     * @warning Valid for at most writeSpace() bytes, until bytesWritten() or reset().
     */
    uint8_t *getWritePtr();

    /**
     * @brief Returns the current read pointer.
     * @return Address of the next unread byte.
     * @warning Valid for at most readSpace() bytes, until bytesWasRead() or reset().
     */
    uint8_t *getReadPtr();

    /**
     * @brief Resets pointers and counters to empty while retaining allocated storage.
     */
    void reset();

private:
    static constexpr size_t MAIN_BUFFER_SIZE = UINT16_MAX * 10; ///< Main-region capacity in bytes.
    static constexpr size_t RESERVE_BUFFER_SIZE = UINT16_MAX;   ///< Reserve capacity for blocks spanning wraparound.
    static constexpr size_t MAX_RETURN = UINT16_MAX;            ///< Maximum value returned by space queries.

    size_t m_mainBuffSize = MAIN_BUFFER_SIZE;   ///< Main-region capacity.
    size_t m_resBuffSize = RESERVE_BUFFER_SIZE; ///< Reserve-region capacity.
    size_t m_maxBlockSize = 0;                  ///< Largest block requested by the decoder.
    size_t m_writeSpace = 0;                    ///< Last calculated writable block size.
    size_t m_readSpace = 0;                     ///< Last calculated readable block size.

    ps_ptr<uint8_t> m_buffer;        ///< Owned PSRAM storage.
    uint8_t *m_startPtr = nullptr;   ///< Main-region start.
    uint8_t *m_endPtr = nullptr;     ///< Main-region end and reserve-region start.
    uint8_t *m_buffEnd = nullptr;    ///< Reserve-region end.
    uint8_t *m_writePtr = nullptr;   ///< Current write pointer.
    uint8_t *m_readPtr = nullptr;    ///< Current read pointer.

    bool m_init = false;    ///< Buffer storage allocated.
    bool m_isEmpty = true;  ///< No unread data.
    bool m_isFull = false;  ///< Buffer completely occupied.

    SemaphoreHandle_t m_mutex = nullptr; ///< Protects pointer updates.
};

#endif // AUDIO_LITE_AUDIOBUFFER_H
