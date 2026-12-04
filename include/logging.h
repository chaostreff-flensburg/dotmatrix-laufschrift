#pragma once

#include <esp32-hal-log.h>

// All modules log through these macros so the format and backend can be changed in one place.
// The level is set with -D CORE_DEBUG_LEVEL in platformio.ini. Never log from an ISR.
#define LOG_ERROR(tag, format, ...) log_e("[%s] " format, tag, ##__VA_ARGS__)
#define LOG_WARN(tag, format, ...) log_w("[%s] " format, tag, ##__VA_ARGS__)
#define LOG_INFO(tag, format, ...) log_i("[%s] " format, tag, ##__VA_ARGS__)
#define LOG_DEBUG(tag, format, ...) log_d("[%s] " format, tag, ##__VA_ARGS__)
