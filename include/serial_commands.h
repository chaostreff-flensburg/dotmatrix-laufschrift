#pragma once

#include <cstddef>

// Text commands typed into the serial monitor (115200 baud), one per line:
//   list   show the data stored in flash: last seen mention id and the account list
//   clear  empty the account list (also in flash) and show the default message again
//   reset  like clear, and also forget the newest seen mention, then poll right away
//   block <account>    never show this account (kept in flash), e.g. "block user@example.social" or "block @user";
//                      also removes it from the shown accounts
//   unblock <account>  remove the account from the blocked list
//   blocked            show the blocked accounts
//   help   list the commands
namespace dotmatrix::serial_commands {

// Longest accepted command line ("unblock " + a full account name); longer lines are dropped.
inline constexpr size_t lineBufferBytes = 160;

/**
 * @brief Reads the characters that have arrived and runs a command once its line is complete. Call from loop();
 *        never blocks.
 */
void update();

} // namespace dotmatrix::serial_commands
