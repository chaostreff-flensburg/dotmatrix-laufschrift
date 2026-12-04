#pragma once

#include <cstdint>

#include "error_code.h"

// WiFi station connection using wifiSsid / wifiPassword from secrets.h
namespace dotmatrix::wifi {

inline constexpr uint32_t connectTimeoutMillis = 20000;
inline constexpr uint32_t statusPollMillis = 250;

/**
 * @brief Connects unless already connected, waiting up to connectTimeoutMillis.
 *
 * Blocks the calling FreeRTOS task (uses vTaskDelay); never call it from loop() or an ISR.
 *
 * @return ErrorCode::Ok when connected, otherwise ErrorCode::WifiConnectTimeout.
 */
[[nodiscard]] ErrorCode ensureConnected();

} // namespace dotmatrix::wifi
