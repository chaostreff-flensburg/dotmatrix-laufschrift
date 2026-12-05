#pragma once

// Detects whether the board is plugged into a USB host (PC) or only into a charger.
//
// A host sends a USB Start-of-Frame packet every millisecond on D+/D-; chargers (including USB PD) never do.
// Needs the native USB-Serial/JTAG port (ARDUINO_USB_MODE=1).
namespace dotmatrix::usb_host {

/**
 * @brief Samples the USB state. Call from loop() as often as you like; it rate-limits itself and never blocks.
 */
void update();

/**
 * @brief Debounced host state. Reports true immediately when a host shows up, but only reports false once no host
 *        has been seen for usbHostGoneMillis. Starts out true, so the board stays dim right after power-on.
 */
[[nodiscard]] bool isConnected();

} // namespace dotmatrix::usb_host
