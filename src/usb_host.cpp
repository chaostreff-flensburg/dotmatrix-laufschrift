#include "usb_host.h"

#include <Arduino.h>
#include <HWCDC.h>

#include "config.h"
#include "logging.h"

#if ARDUINO_USB_MODE != 1
#error "usb_host needs the USB-Serial/JTAG port (ARDUINO_USB_MODE=1)"
#endif

namespace dotmatrix::usb_host {
namespace {

constexpr const char* logTag = "usb_host";
constexpr uint32_t samplePeriodMillis = 50;

uint32_t lastSampleMillis = 0;
uint32_t lastHostSeenMillis = 0;
bool connected = true;
bool hostReported = false;

} // namespace

void update() {
    const uint32_t now = millis();
    if (now - lastSampleMillis < samplePeriodMillis) return;
    lastSampleMillis = now;

    // True while the host's Start-of-Frame counter keeps advancing.
    if (HWCDC::isPlugged()) {
        lastHostSeenMillis = now;
        if (!connected || !hostReported) {
            connected = true;
            hostReported = true;
            LOG_INFO(logTag, "USB host connected");
        }
    } else if (connected && now - lastHostSeenMillis >= usbHostGoneMillis) {
        connected = false;
        hostReported = false;
        LOG_INFO(logTag, "No USB host, running on a charger");
    }
}

bool isConnected() {
    return connected;
}

} // namespace dotmatrix::usb_host
