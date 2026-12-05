#include "AudioBuffer.h"

#include <esp_log.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstring>

// PSRAM buffer with a main region followed by a reserve region for contiguous reads spanning the main region's end.
//
// State 1: read pointer precedes write pointer.
//
// m_startPtr        m_readPtr                m_writePtr                     m_endPtr        m_buffEnd
// v                 v                        v                              v               v
// +-------------------------------------------------------------------------+---------------+
// |                 |<----- readSpace ------>|<---------------- writeSpace ---------------->|
// |<---- free ----->|<------ occupied ------>|<------------------- free ------------------->|
// |<--------------------------- m_mainBuffSize ---------------------------->|<m_resBuffSize>|
//
// State 2: write pointer has wrapped and precedes read pointer.
//
// m_startPtr                    m_writePtr               m_readPtr          m_endPtr        m_buffEnd
// v                             v                        v                  v               v
// +-------------------------------------------------------------------------+---------------+
// |                             |<----- writeSpace ----->|<---------- readSpace ----------->|
// |<--------- occupied -------->|<-------- free -------->|<----------- occupied ----------->|
//
// Once the reserve is full and the read pointer permits it, writeSpace() copies the reserve to the main region's start and sets the write pointer to m_startPtr + m_resBuffSize.
// When reading from the reserve and the writer is far enough into the main region, readSpace() moves the read pointer to m_startPtr + (m_readPtr - m_endPtr).

namespace {
    const char *TAG = "audio-lite";

    constexpr TickType_t OVERRUN_THROTTLE_TICKS = 100; ///< Delay after an invariant violation to throttle persistent errors.
}

// ===================================================================
// Construction and initialization.
// ===================================================================

/**
 * @brief Constructs the buffer without allocating its storage.
 */
AudioBuffer::AudioBuffer()
{
}

/**
 * @brief Releases the semaphore. The owned PSRAM storage is released with its member.
 */
AudioBuffer::~AudioBuffer()
{
    if (m_mutex)
    {
        vSemaphoreDelete(m_mutex);
        m_mutex = nullptr;
    }
}

/**
 * @brief Allocates PSRAM storage and initializes pointers.
 */
size_t AudioBuffer::init()
{
    if (m_init)
        return m_mainBuffSize;

    if (!m_buffer.alloc(m_mainBuffSize + m_resBuffSize, "AudioBuffer"))
    {
        ESP_LOGE(TAG, "AudioBuffer: %zu bytes of PSRAM unavailable", m_mainBuffSize + m_resBuffSize);
        return 0;
    }

    m_mutex = xSemaphoreCreateBinary();
    if (!m_mutex)
    {
        ESP_LOGE(TAG, "AudioBuffer: semaphore could not be created");
        m_buffer.reset();
        return 0;
    }
    xSemaphoreGive(m_mutex);

    m_startPtr = m_buffer.get();
    m_endPtr = m_startPtr + m_mainBuffSize;
    m_buffEnd = m_endPtr + m_resBuffSize;

    m_init = true;
    reset();

    return m_mainBuffSize;
}

/**
 * @brief Returns main-region capacity.
 */
size_t AudioBuffer::getBufsize()
{
    return m_mainBuffSize;
}

/**
 * @brief Sets the maximum decoder block size.
 */
void AudioBuffer::setMaxBlocksize(uint32_t mbs)
{
    m_maxBlockSize = mbs;
}

/**
 * @brief Returns the decoder's largest contiguous input request.
 */
size_t AudioBuffer::getMaxBlockSize()
{
    return m_maxBlockSize;
}

// ===================================================================
// Space queries.
// ===================================================================

/**
 * @brief Returns total free space.
 */
size_t AudioBuffer::freeSpace()
{
    if (!m_init)
        return 0;

    if (m_readPtr == m_writePtr)
    {
        if (m_isEmpty)
            return m_mainBuffSize;

        if (m_isFull)
            return 0;

        ESP_LOGE(TAG, "freeSpace: writePtr == readPtr, but neither empty nor full (w %zu, r %zu)", static_cast<size_t>(m_writePtr - m_startPtr), static_cast<size_t>(m_readPtr - m_startPtr));
    }

    if (m_readPtr < m_writePtr)
    {
        if (m_writePtr > m_endPtr)
            return static_cast<size_t>(m_readPtr - m_startPtr);

        return static_cast<size_t>(m_endPtr - m_writePtr) + static_cast<size_t>(m_readPtr - m_startPtr);
    }

    return static_cast<size_t>(m_readPtr - m_writePtr);
}

/**
 * @brief Returns occupied space.
 */
size_t AudioBuffer::bufferFilled()
{
    if (!m_init)
        return 0;

    xSemaphoreTake(m_mutex, portMAX_DELAY);
    size_t filled = 0;

    if (m_readPtr == m_writePtr)
    {
        if (m_isEmpty)
        {
            filled = 0;
            goto end;
        }
        if (m_isFull)
        {
            filled = m_mainBuffSize;
            goto end;
        }
        ESP_LOGE(TAG, "bufferFilled: writePtr == readPtr, but neither empty nor full (w %zu, r %zu)", static_cast<size_t>(m_writePtr - m_startPtr), static_cast<size_t>(m_readPtr - m_startPtr));
    }

    if (m_readPtr < m_writePtr)
    {
        filled = static_cast<size_t>(m_writePtr - m_readPtr);
        goto end;
    }

    filled = static_cast<size_t>(m_endPtr - m_readPtr) + static_cast<size_t>(m_writePtr - m_startPtr);

end:
    xSemaphoreGive(m_mutex);
    return filled;
}

/**
 * @brief Returns contiguous writable space at the write pointer.
 */
size_t AudioBuffer::writeSpace()
{
    if (!m_init)
        return 0;

    xSemaphoreTake(m_mutex, portMAX_DELAY);
    m_writeSpace = 0;

    size_t spaceToEnd = static_cast<size_t>(m_buffEnd - m_writePtr);

    if (m_isFull)
    {
        m_writeSpace = 0;
        goto end;
    }

    if (m_isEmpty)
    {
        m_writeSpace = std::min(MAX_RETURN, spaceToEnd);
        goto end;
    }

    // Reserve full: copy it back to the beginning only if the read pointer permits it.
    if (spaceToEnd == 0)
    {
        if (m_readPtr > m_startPtr + m_resBuffSize)
        {
            memcpy(m_startPtr, m_endPtr, m_resBuffSize);
            m_writePtr = m_startPtr + m_resBuffSize;
        }
    }

    if (m_writePtr < m_readPtr)
    {
        if (m_readPtr >= m_endPtr)
        {
            // The read pointer is in the reserve. The write pointer must not enter it.
            m_writeSpace = std::min(MAX_RETURN, static_cast<size_t>(m_endPtr - m_writePtr));
        }
        else
        {
            m_writeSpace = std::min(MAX_RETURN, static_cast<size_t>(m_readPtr - m_writePtr));
        }
        goto end;
    }

    if (m_writePtr > m_readPtr)
    {
        m_writeSpace = std::min(MAX_RETURN, spaceToEnd);
        goto end;
    }

    ESP_LOGE(TAG, "writeSpace: writePtr == readPtr, but neither empty nor full (w %zu, r %zu)", static_cast<size_t>(m_writePtr - m_startPtr), static_cast<size_t>(m_readPtr - m_startPtr));

end:
    xSemaphoreGive(m_mutex);
    return m_writeSpace;
}

/**
 * @brief Returns a contiguous readable block at the read pointer.
 */
size_t AudioBuffer::readSpace()
{
    if (!m_init)
        return 0;

    xSemaphoreTake(m_mutex, portMAX_DELAY);

    // Reader in reserve, writer sufficiently far into the main region: wrap the reader.
    if (m_readPtr >= m_endPtr && m_writePtr <= m_endPtr)
    {
        size_t len = static_cast<size_t>(m_readPtr - m_endPtr);
        if (m_writePtr > m_startPtr + len)
            m_readPtr = m_startPtr + len;
    }

    m_readSpace = 0;

    if (m_isEmpty)
        goto end;

    if (m_isFull)
    {
        m_readSpace = std::min(MAX_RETURN, static_cast<size_t>(m_buffEnd - m_readPtr));
        goto end;
    }

    if (m_readPtr < m_writePtr)
    {
        m_readSpace = std::min(MAX_RETURN, static_cast<size_t>(m_writePtr - m_readPtr));
        goto end;
    }

    if (m_readPtr > m_writePtr)
    {
        m_readSpace = std::min(MAX_RETURN, static_cast<size_t>(m_buffEnd - m_readPtr));
        goto end;
    }

    ESP_LOGE(TAG, "readSpace: writePtr == readPtr, but neither empty nor full (w %zu, r %zu)", static_cast<size_t>(m_writePtr - m_startPtr), static_cast<size_t>(m_readPtr - m_startPtr));

end:
    xSemaphoreGive(m_mutex);
    return m_readSpace;
}

// ===================================================================
// Advance pointers.
// ===================================================================

/**
 * @brief Advances the write pointer.
 */
void AudioBuffer::bytesWritten(size_t bw)
{
    if (!m_init)
        return;

    xSemaphoreTake(m_mutex, portMAX_DELAY);

    if (!bw)
        goto end;

    if (bw > m_writeSpace)
        ESP_LOGE(TAG, "bytesWritten: bw %zu exceeds the queried writeSpace %zu", bw, m_writeSpace);

    if (m_writePtr < m_readPtr && m_writePtr + bw > m_readPtr)
    {
        ESP_LOGE(TAG, "bytesWritten: writePtr overtakes readPtr (w %zu, r %zu, bw %zu)", static_cast<size_t>(m_writePtr - m_startPtr), static_cast<size_t>(m_readPtr - m_startPtr), bw);
        m_writePtr = m_readPtr;
        goto end;
    }

    if (m_writePtr + bw > m_buffEnd)
    {
        ESP_LOGE(TAG, "bytesWritten: writePtr overruns buffEnd (w %zu, end %zu, bw %zu)", static_cast<size_t>(m_writePtr - m_startPtr), static_cast<size_t>(m_buffEnd - m_startPtr), bw);
        m_writePtr = m_buffEnd;
        goto end;
    }

    m_writePtr += bw;
    if (m_writePtr == m_readPtr)
        m_isFull = true;

    m_isEmpty = false;

end:
    xSemaphoreGive(m_mutex);
}

/**
 * @brief Advances the read pointer.
 */
void AudioBuffer::bytesWasRead(size_t br)
{
    if (!m_init)
        return;

    xSemaphoreTake(m_mutex, portMAX_DELAY);

    if (!br)
        goto end;

    if (m_readSpace < br)
    {
        ESP_LOGE(TAG, "bytesWasRead: br %zu exceeds the queried readSpace %zu", br, m_readSpace);
        vTaskDelay(OVERRUN_THROTTLE_TICKS);
        goto end;
    }

    if (m_readPtr < m_writePtr && m_readPtr + br > m_writePtr)
    {
        ESP_LOGE(TAG, "bytesWasRead: readPtr overtakes writePtr (r %zu, w %zu, br %zu)", static_cast<size_t>(m_readPtr - m_startPtr), static_cast<size_t>(m_writePtr - m_startPtr), br);
        m_readPtr = m_writePtr;
        vTaskDelay(OVERRUN_THROTTLE_TICKS);
        goto end;
    }

    if (m_readPtr + br > m_buffEnd)
    {
        ESP_LOGE(TAG, "bytesWasRead: readPtr overruns buffEnd (r %zu, end %zu, br %zu)", static_cast<size_t>(m_readPtr - m_startPtr), static_cast<size_t>(m_buffEnd - m_startPtr), br);
        m_readPtr = m_buffEnd;
        vTaskDelay(OVERRUN_THROTTLE_TICKS);
        goto end;
    }

    m_readPtr += br;
    if (m_readPtr == m_writePtr)
        m_isEmpty = true;

    m_isFull = false;

end:
    xSemaphoreGive(m_mutex);
}

// ===================================================================
// Pointer access and reset.
// ===================================================================

/**
 * @brief Returns the current write pointer.
 */
uint8_t *AudioBuffer::getWritePtr()
{
    return m_writePtr;
}

/**
 * @brief Returns the current read pointer.
 */
uint8_t *AudioBuffer::getReadPtr()
{
    return m_readPtr;
}

/**
 * @brief Resets the buffer to empty.
 */
void AudioBuffer::reset()
{
    if (!m_init)
        return;

    m_writePtr = m_startPtr;
    m_readPtr = m_startPtr;
    m_isEmpty = true;
    m_isFull = false;
    m_readSpace = 0;
    m_writeSpace = std::min(MAX_RETURN, static_cast<size_t>(m_buffEnd - m_writePtr));
}
