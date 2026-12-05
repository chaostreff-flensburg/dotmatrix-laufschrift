#pragma once

#include <esp32-hal-log.h>

// All modules log through these macros so the format and backend can be changed in one place.
// The level is set with -D CORE_DEBUG_LEVEL in platformio.ini. Never log from an ISR.
//
// A disabled level still "uses" its arguments (without evaluating them), so values that only exist for logging do
// not trigger -Wunused warnings when CORE_DEBUG_LEVEL is lowered.

namespace dotmatrix::logging_detail {

template <typename... Args>
inline void ignoreArguments(const Args&... /*unused*/) {
}

} // namespace dotmatrix::logging_detail

#define LOG_DISABLED_(tag, format, ...)                                                                                \
    do {                                                                                                               \
        if (false) {                                                                                                   \
            ::dotmatrix::logging_detail::ignoreArguments(tag, format, ##__VA_ARGS__);                                  \
        }                                                                                                              \
    } while (false)

#if ARDUHAL_LOG_LEVEL >= ARDUHAL_LOG_LEVEL_ERROR
#define LOG_ERROR(tag, format, ...) log_e("[%s] " format, tag, ##__VA_ARGS__)
#else
#define LOG_ERROR(tag, format, ...) LOG_DISABLED_(tag, format, ##__VA_ARGS__)
#endif

#if ARDUHAL_LOG_LEVEL >= ARDUHAL_LOG_LEVEL_WARN
#define LOG_WARN(tag, format, ...) log_w("[%s] " format, tag, ##__VA_ARGS__)
#else
#define LOG_WARN(tag, format, ...) LOG_DISABLED_(tag, format, ##__VA_ARGS__)
#endif

#if ARDUHAL_LOG_LEVEL >= ARDUHAL_LOG_LEVEL_INFO
#define LOG_INFO(tag, format, ...) log_i("[%s] " format, tag, ##__VA_ARGS__)
#else
#define LOG_INFO(tag, format, ...) LOG_DISABLED_(tag, format, ##__VA_ARGS__)
#endif

#if ARDUHAL_LOG_LEVEL >= ARDUHAL_LOG_LEVEL_DEBUG
#define LOG_DEBUG(tag, format, ...) log_d("[%s] " format, tag, ##__VA_ARGS__)
#else
#define LOG_DEBUG(tag, format, ...) LOG_DISABLED_(tag, format, ##__VA_ARGS__)
#endif
