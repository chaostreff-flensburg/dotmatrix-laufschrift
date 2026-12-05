#pragma once

#include <array>
#include <cstdint>

namespace dotmatrix {

inline constexpr const char* mastodonHost = "chaos.social";
inline constexpr auto requiredTags = std::to_array<const char*>({"neuhier"});
inline constexpr bool allowPrivateMentions = true;
inline constexpr bool mastodonDebug = false;
inline constexpr bool excludeDomainPart = true;

// "%u" is replaced by the account, e.g. "@user@chaos.social" (or "@user" with excludeDomainPart)
inline constexpr const char* messageTemplate = "%u ist jetzt auch bei Mastodon! <3 <3 <3   ";
inline constexpr const char* placeholderName = "Deine Mudda";

inline constexpr uint32_t pollIntervalMillis = 90UL * 1000UL;

// Accounts shown one after another; when the list is full a new account replaces the oldest one
inline constexpr uint8_t maxShownAccounts = 10;
// Minutes without a new account until the list is cleared and the default message is shown again (-1 = never)
inline constexpr int32_t clearAccountsAfterMinutes = 120;

// Maximum number of blocked accounts (locking managed over Serial commands)
inline constexpr uint8_t maxBlockedAccounts = 20;

// Hardware config
inline constexpr uint8_t matrixModuleCount = 20; // number of 8x8 modules
inline constexpr uint8_t clockPin = 8;
inline constexpr uint8_t chipSelectPin = 9;
inline constexpr uint8_t dataPin = 10;
inline constexpr uint8_t ledIntensity = 7; // Brightness 0...15 (0 is not dimmest but not of)

inline constexpr uint8_t usbHostLedIntensity = 0;
inline constexpr uint32_t usbHostGoneMillis = 2000; // ms before an USB host is declared as gone

// Scrolling
inline constexpr uint16_t scrollSpeed = 25; // frame delay value
inline constexpr uint16_t scrollPauseMillis = 0; // in ms

} // namespace dotmatrix
