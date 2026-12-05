#include "serial_commands.h"

#include <Arduino.h>
#include <array>
#include <cstring>
#include <strings.h>

#include "logging.h"
#include "mastodon.h"

namespace dotmatrix::serial_commands {
namespace {

constexpr const char* logTag = "serial";

std::array<char, lineBufferBytes> line{};
size_t lineLength = 0;
bool isLineTooLong = false;

bool isBlank(char character) {
    return character == ' ' || character == '\t';
}

char* skipBlanks(char* text) {
    while (isBlank(*text)) {
        text++;
    }
    return text;
}

void runBlockCommand(const char* argument, bool shouldBlock) {
    const char* commandName = shouldBlock ? "block" : "unblock";
    if (argument[0] == '\0' || std::strpbrk(argument, " \t") != nullptr) {
        LOG_WARN(logTag, "usage: %s <account>, e.g. %s user@example.social", commandName, commandName);
        return;
    }
    const bool isAccepted = shouldBlock ? mastodon::requestBlock(argument) : mastodon::requestUnblock(argument);
    if (!isAccepted) {
        LOG_WARN(logTag, "%s %s failed: invalid account or too many pending requests", commandName, argument);
    }
}

void runCommand(char* text) {
    // Split "command argument" at the first blank; trailing blanks are already cut off.
    char* command = skipBlanks(text);
    char* argument = command;
    while (*argument != '\0' && !isBlank(*argument)) {
        argument++;
    }
    if (*argument != '\0') {
        *argument = '\0';
        argument = skipBlanks(argument + 1);
    }

    if (command[0] == '\0') {
        return;
    }
    if (strcasecmp(command, "clear") == 0) {
        LOG_INFO(logTag, "clearing the account list");
        mastodon::requestClear(false);
    } else if (strcasecmp(command, "reset") == 0) {
        LOG_INFO(logTag, "clearing the account list and forgetting the last mention");
        mastodon::requestClear(true);
    } else if (strcasecmp(command, "list") == 0) {
        mastodon::requestListStored();
    } else if (strcasecmp(command, "block") == 0) {
        runBlockCommand(argument, true);
    } else if (strcasecmp(command, "unblock") == 0) {
        runBlockCommand(argument, false);
    } else if (strcasecmp(command, "blocked") == 0) {
        mastodon::requestListBlocked();
    } else if (strcasecmp(command, "help") == 0) {
        LOG_INFO(logTag, "commands: list (show the stored data), clear (empty the account list), "
                         "reset (clear list and re-check latest mentions), block <account>, unblock <account>, "
                         "blocked (shows all blocked accounts), help");
    } else {
        LOG_WARN(logTag, "unknown command '%s', type help", command);
    }
}

void finishLine() {
    if (isLineTooLong) {
        LOG_WARN(logTag, "command too long, ignored");
    } else {
        while (lineLength > 0 && isBlank(line[lineLength - 1])) {
            lineLength--;
        }
        if (lineLength > 0) {
            line[lineLength] = '\0';
            runCommand(line.data());
        }
    }
    lineLength = 0;
    isLineTooLong = false;
}

} // namespace

void update() {
    while (Serial.available() > 0) {
        const int received = Serial.read();
        if (received < 0) {
            return;
        }
        const char character = static_cast<char>(received);
        // Terminals send \r, \n or both; an empty line from the second one is ignored.
        if (character == '\r' || character == '\n') {
            finishLine();
        } else if (lineLength < line.size() - 1) {
            line[lineLength] = character;
            lineLength++;
        } else {
            isLineTooLong = true;
        }
    }
}

} // namespace dotmatrix::serial_commands
