#ifndef AUDIO_LITE_AUDIOTIME_H
#define AUDIO_LITE_AUDIOTIME_H

/**
 * @file AudioTime.h
 * @brief Library time base.
 */

#include <esp_timer.h>

#include <cstdint>

/**
 * @brief Returns milliseconds since system startup.
 * @return Milliseconds modulo 2^32, wrapping after approximately 49.7 days.
 * Replaces Arduino millis(). Use unsigned differences for timeout calculations.
 */
inline uint32_t audio_millis()
{
    return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

#endif // AUDIO_LITE_AUDIOTIME_H
