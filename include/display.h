#pragma once

#include <array>
#include <cstddef>

#include "error_code.h"

// Scrolling text output on the MAX72xx dot matrix (via MD_Parola)
namespace dotmatrix::display {

inline constexpr size_t messageBufferBytes = 256;

using Message = std::array<char, messageBufferBytes>;

/**
 * @brief Initializes the display hardware. Call once from setup().
 * @return ErrorCode::DisplayInitFailed if MD_Parola could not allocate its buffers.
 */
[[nodiscard]] ErrorCode begin();

/**
 * @brief Drives the animation. Call from loop() as often as possible; never blocks.
 * @return true once the current message has scrolled through completely and the next one should be shown.
 */
[[nodiscard]] bool update();

/**
 * @brief Starts scrolling a UTF-8 message from the beginning. Call after begin() and whenever update() returned true.
 *        Longer messages are truncated; characters outside Latin-1 are dropped.
 */
void showMessage(const char* utf8Message);

/**
 * @brief Selects usbHostLedIntensity while powered from a USB host, ledIntensity otherwise. Call after begin();
 *        cheap to call every loop() because the display is only written when the value changes.
 */
void setUsbHostPowered(bool hostPowered);

} // namespace dotmatrix::display
