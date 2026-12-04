#pragma once

// Decides what the display shows: the accounts from the Mastodon list one after another, or the default message
// with placeholderName while the list is empty.
namespace dotmatrix::ticker {

/**
 * @brief Picks up list changes and starts the next message whenever a scroll pass has finished. Call from loop();
 *        never blocks. display::begin() must have succeeded.
 */
void update();

} // namespace dotmatrix::ticker
