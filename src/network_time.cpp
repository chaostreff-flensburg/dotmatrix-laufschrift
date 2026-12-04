#include "network_time.h"

#include <Arduino.h>

#include "logging.h"

namespace dotmatrix::ntp {
namespace {

constexpr const char* logTag = "time";
constexpr int32_t utcOffsetSeconds = 0;
constexpr int32_t daylightSavingOffsetSeconds = 0;

bool isClockValid() {
    return time(nullptr) >= earliestValidUnixTime;
}

} // namespace

ErrorCode synchronize() {
    if (isClockValid()) return ErrorCode::Ok;

    configTime(utcOffsetSeconds, daylightSavingOffsetSeconds, ntpServers[0], ntpServers[1], ntpServers[2]);
    const uint32_t startMillis = millis();
    while (!isClockValid() && millis() - startMillis < syncTimeoutMillis) {
        vTaskDelay(pdMS_TO_TICKS(syncPollMillis));
    }
    if (!isClockValid()) {
        return ErrorCode::TimeSyncTimeout;
    }

    LOG_INFO(logTag, "clock synchronized");
    return ErrorCode::Ok;
}

} // namespace dotmatrix::ntp
