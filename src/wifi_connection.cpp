#include "wifi_connection.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_netif_ip_addr.h>

#include "logging.h"
#include "secrets.h"

namespace dotmatrix::wifi {
namespace {

constexpr const char* logTag = "wifi";

} // namespace

ErrorCode ensureConnected() {
    if (WiFi.status() == WL_CONNECTED) return ErrorCode::Ok;

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    LOG_INFO(logTag, "connecting to %s", wifiSsid);
    WiFi.disconnect();
    WiFi.begin(wifiSsid, wifiPassword);

    const uint32_t startMillis = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startMillis < connectTimeoutMillis) {
        vTaskDelay(pdMS_TO_TICKS(statusPollMillis));
    }
    if (WiFi.status() != WL_CONNECTED) {
        return ErrorCode::WifiConnectTimeout;
    }

    const esp_ip4_addr_t address{static_cast<uint32_t>(WiFi.localIP())};
    LOG_INFO(logTag, "connected, IP " IPSTR, IP2STR(&address));
    return ErrorCode::Ok;
}

} // namespace dotmatrix::wifi
