#include <Arduino.h>

#include "display.h"
#include "logging.h"
#include "mastodon.h"
#include "serial_commands.h"
#include "ticker.h"
#include "usb_host.h"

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
    // Dim while plugged into a PC so the display stays within the port's current limit.
    dotmatrix::usb_host::update();
    dotmatrix::display::setUsbHostPowered(dotmatrix::usb_host::isConnected());

    dotmatrix::serial_commands::update();
    dotmatrix::ticker::update();
}
