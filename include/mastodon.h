#pragma once

#include <cstddef>
#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <optional>

#include "display.h"
#include "error_code.h"

// Mastodon -> ticker
//
// A background task connects to WiFi, syncs the clock (needed for TLS) and polls the mention notifications of the
// account behind mastodonToken every pollIntervalMillis. The newest public/unlisted post that contains all
// requiredTags produces a new ticker message from messageTemplate with the author's account. The last account is
// kept across reboots.
namespace dotmatrix::mastodon {

inline constexpr uint32_t httpTimeoutMillis = 15000;
inline constexpr uint32_t mentionsPerRequest = 20;
inline constexpr size_t urlBufferBytes = 256;
inline constexpr size_t authorizationHeaderBytes = 128;
// "@" + username (max. 30) + "@" + instance domain
inline constexpr size_t accountBufferBytes = 128;
// Mastodon ids are 64-bit numbers sent as decimal strings.
inline constexpr size_t notificationIdBytes = 32;

inline constexpr const char* taskName = "mastodon";
// The TLS handshake runs on this stack; check the "stack headroom" debug log before shrinking it.
inline constexpr uint32_t taskStackBytes = 12 * 1024;
inline constexpr UBaseType_t taskPriority = 1;
// loop() and the bit-banged display run on core 1; a TLS handshake there would stall the scrolling.
inline constexpr BaseType_t taskCore = 0;

/**
 * @brief Queues the last known (or placeholder) message and starts the background task. Call once from setup().
 * @return ErrorCode::QueueCreateFailed, ErrorCode::StorageUnavailable or ErrorCode::TaskCreateFailed on failure.
 */
[[nodiscard]] ErrorCode begin();

/**
 * @brief Takes the newest ticker message, if there is one. Call from loop(); never blocks.
 * @return UTF-8 message, or std::nullopt if nothing changed since the last call.
 */
[[nodiscard]] std::optional<display::Message> takeMessage();

} // namespace dotmatrix::mastodon
