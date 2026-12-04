#include <Arduino.h>

#include "display.h"
#include "logging.h"
#include "mastodon.h"

namespace {

constexpr const char* logTag = "main";
constexpr uint32_t serialBaudRate = 115200;

} // namespace

void setup() {
    Serial.begin(serialBaudRate);
    // Routes the core's log output to the USB CDC port instead of UART0.
    Serial.setDebugOutput(true);
    LOG_INFO(logTag, "Parola scrolling display starting");

    const dotmatrix::ErrorCode displayError = dotmatrix::display::begin();
    if (displayError != dotmatrix::ErrorCode::Ok) {
        LOG_ERROR(logTag, "display: %s", dotmatrix::toString(displayError));
    }
    const dotmatrix::ErrorCode mastodonError = dotmatrix::mastodon::begin();
    if (mastodonError != dotmatrix::ErrorCode::Ok) {
        LOG_ERROR(logTag, "mastodon: %s", dotmatrix::toString(mastodonError));
    }
}

void loop() {
    const std::optional<dotmatrix::display::Message> message = dotmatrix::mastodon::takeMessage();
    if (message) {
        dotmatrix::display::setMessage(message->data());
    }
    dotmatrix::display::update();
}
