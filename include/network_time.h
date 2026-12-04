#pragma once

#include <array>
#include <cstdint>
#include <ctime>

#include "error_code.h"

// System clock via NTP (UTC). A correct clock lets TLS check certificate dates.
namespace dotmatrix::ntp {

// Tried in this order.
inline constexpr std::array<const char*, 3> ntpServers{"ptbtime1.ptb.de", "time.cloudflare.com", "de.pool.ntp.org"};
inline constexpr uint32_t syncTimeoutMillis = 15000;
inline constexpr uint32_t syncPollMillis = 200;
// Any clock reading before this means NTP has not synced yet.
inline constexpr time_t earliestValidUnixTime = 1700000000;

/**
 * @brief Syncs the clock over NTP unless it already holds a plausible date.
 *
 * Needs WiFi. Blocks the calling FreeRTOS task up to syncTimeoutMillis (uses vTaskDelay); never call it from
 * loop() or an ISR.
 *
 * @return ErrorCode::Ok when the clock is valid, otherwise ErrorCode::TimeSyncTimeout.
 */
[[nodiscard]] ErrorCode synchronize();

} // namespace dotmatrix::ntp
