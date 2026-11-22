#include <cstdint>

/**
 * @brief Optional early output hook, overridden by a strong application definition.
 */
void __attribute__((weak)) audio_output_process_i2s(int32_t *, int16_t, uint32_t) {}
