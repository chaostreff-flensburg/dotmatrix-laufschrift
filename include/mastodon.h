#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <optional>

#include "config.h"
#include "error_code.h"

// Mastodon -> ticker
//
// A background task connects to WiFi, syncs the clock (needed for TLS) and polls the mention notifications of the
// account behind mastodonToken every pollIntervalMillis. Authors of public/unlisted posts (plus followers-only and
// direct posts with allowPrivateMentions) that contain all requiredTags are collected in a list of at most maxShownAccounts entries. The list is cleared after
// clearAccountsAfterMinutes without a new account and is kept across reboots. Mentions from blocked accounts (also kept
// in flash, see requestBlock()) are ignored.
namespace dotmatrix::mastodon {

inline constexpr uint32_t httpTimeoutMillis = 15000;
// Response header lines must fit into one receive buffer; Mastodon's pagination Link header is a few hundred bytes.
inline constexpr uint16_t httpReceiveBufferBytes = 2048;
inline constexpr size_t responseChunkBytes = 512;
inline constexpr int32_t httpStatusTooManyRequests = 429;
inline constexpr int32_t endOfStream = -1;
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

using AccountName = std::array<char, accountBufferBytes>;

/**
 * @brief Accounts to show, oldest first. Only the first count entries are valid.
 */
struct AccountList {
    std::array<AccountName, maxShownAccounts> accounts{};
    uint8_t count = 0;
};

/**
 * @brief Accounts whose mentions are ignored, in the form of Mastodon's acct field: "user" for accounts on
 *        mastodonHost, "user@other.domain" for remote ones. Only the first count entries are valid.
 */
struct BlockedAccountList {
    std::array<AccountName, maxBlockedAccounts> accounts{};
    uint8_t count = 0;
};

/**
 * @brief Restores the stored account list and starts the background task. Call once from setup().
 * @return ErrorCode::QueueCreateFailed, ErrorCode::StorageUnavailable or ErrorCode::TaskCreateFailed on failure.
 */
[[nodiscard]] ErrorCode begin();

/**
 * @brief Takes the current account list if it changed since the last call. Call from loop(); never blocks.
 * @return Copy of the list, or std::nullopt if nothing changed.
 */
[[nodiscard]] std::optional<AccountList> takeAccountList();

/**
 * @brief Asks the background task to empty the account list, in RAM and in flash. Never blocks; the task handles the
 *        request within a moment, or after the poll that is currently running.
 * @param forgetLastMention Also forget the newest seen mention and poll right away, so the latest mentions are
 *        checked again.
 */
void requestClear(bool forgetLastMention);

/**
 * @brief Asks the background task to log the data stored in flash (last seen mention id and account list) to the
 *        serial log. Never blocks; the output appears within a moment, or after the poll that is currently running.
 */
void requestListStored();

/**
 * @brief Asks the background task to add an account to the blocked list in flash and to remove it from the shown
 *        accounts. Never blocks; the result is logged by the task.
 * @param account "user", "@user", "user@domain" or "@user@domain"; "@mastodonHost" is dropped for local accounts.
 * @return false if the name is empty or too long, or too many requests are waiting.
 */
[[nodiscard]] bool requestBlock(const char* account);

/**
 * @brief Asks the background task to remove an account from the blocked list in flash. Never blocks.
 * @param account Same forms as for requestBlock().
 * @return false if the name is empty or too long, or too many requests are waiting.
 */
[[nodiscard]] bool requestUnblock(const char* account);

/**
 * @brief Asks the background task to log the blocked accounts stored in flash. Never blocks.
 */
void requestListBlocked();

} // namespace dotmatrix::mastodon
