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
 */
void update();

/**
 * @brief Queues a new UTF-8 message. It replaces the current one as soon as the current scroll pass has finished.
 *        Longer messages are truncated; characters outside Latin-1 are dropped.
 */
void setMessage(const char* utf8Message);

} // namespace dotmatrix::display
