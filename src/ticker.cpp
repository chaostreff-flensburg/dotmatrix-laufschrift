#include "ticker.h"

#include <cstdio>
#include <string_view>

#include "config.h"
#include "display.h"
#include "mastodon.h"

namespace dotmatrix::ticker {
namespace {

constexpr std::string_view namePlaceholder = "%u";

mastodon::AccountList accountList;
uint8_t nextAccountIndex = 0;

display::Message buildMessage(const char* name) {
    display::Message message{};
    const std::string_view text = messageTemplate;
    const size_t placeholderPosition = text.find(namePlaceholder);
    if (placeholderPosition == std::string_view::npos) {
        std::snprintf(message.data(), message.size(), "%s", messageTemplate);
    } else {
        std::snprintf(message.data(), message.size(), "%.*s%s%s", static_cast<int>(placeholderPosition), text.data(),
                name, text.substr(placeholderPosition + namePlaceholder.size()).data());
    }
    return message;
}

const char* nextName() {
    if (accountList.count == 0) return placeholderName;

    if (nextAccountIndex >= accountList.count) {
        nextAccountIndex = 0;
    }
    const char* name = accountList.accounts[nextAccountIndex].data();
    nextAccountIndex++;
    return name;
}

} // namespace

void update() {
    const std::optional<mastodon::AccountList> changedList = mastodon::takeAccountList();
    if (changedList) {
        accountList = *changedList;
    }

    if (display::update()) {
        display::showMessage(buildMessage(nextName()).data());
    }
}

} // namespace dotmatrix::ticker
