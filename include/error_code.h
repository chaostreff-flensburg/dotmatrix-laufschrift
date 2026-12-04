#pragma once

#include <cstdint>

namespace dotmatrix {

/**
 * @brief Error type shared by all modules. Only setup(), loop() and task main functions log it.
 */
enum class [[nodiscard]] ErrorCode : uint8_t {
    Ok,
    DisplayInitFailed,
    WifiConnectTimeout,
    TimeSyncTimeout,
    HttpInitFailed,
    HttpConnectFailed,
    HttpUnauthorized,
    HttpRateLimited,
    HttpUnexpectedStatus,
    JsonInvalid,
    StorageUnavailable,
    QueueCreateFailed,
    TaskCreateFailed,
};

/**
 * @brief Short description of an error for log output.
 * @return Static string, never nullptr.
 */
[[nodiscard]] constexpr const char* toString(ErrorCode error) {
    switch (error) {
        case ErrorCode::Ok:
            return "ok";
        case ErrorCode::DisplayInitFailed:
            return "display init failed";
        case ErrorCode::WifiConnectTimeout:
            return "wifi connect timeout";
        case ErrorCode::TimeSyncTimeout:
            return "time sync timeout";
        case ErrorCode::HttpInitFailed:
            return "http client init failed";
        case ErrorCode::HttpConnectFailed:
            return "http connection failed";
        case ErrorCode::HttpUnauthorized:
            return "http 401, token wrong or revoked";
        case ErrorCode::HttpRateLimited:
            return "http 429, rate limited";
        case ErrorCode::HttpUnexpectedStatus:
            return "unexpected http status";
        case ErrorCode::JsonInvalid:
            return "invalid json";
        case ErrorCode::StorageUnavailable:
            return "storage unavailable";
        case ErrorCode::QueueCreateFailed:
            return "queue create failed";
        case ErrorCode::TaskCreateFailed:
            return "task create failed";
    }
    return "unknown error";
}

} // namespace dotmatrix
