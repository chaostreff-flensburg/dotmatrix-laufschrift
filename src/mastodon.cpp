#include "mastodon.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <esp_http_client.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "certificate.h"
#include "config.h"
#include "logging.h"
#include "network_time.h"
#include "secrets.h"
#include "wifi_connection.h"

namespace dotmatrix::mastodon {
namespace {

constexpr const char* logTag = "mastodon";
constexpr const char* preferencesNamespace = "mastodon";
constexpr const char* lastIdKey = "lastId";
constexpr const char* accountListKey = "accounts";
// Only the newest list matters, and xQueueOverwrite() needs a queue of length one.
constexpr UBaseType_t queueLength = 1;
constexpr uint32_t millisPerMinute = 60UL * 1000UL;
static_assert(clearAccountsAfterMinutes < 0 || clearAccountsAfterMinutes <= UINT32_MAX / millisPerMinute,
        "clearAccountsAfterMinutes must fit into the millis() range");

QueueHandle_t accountListQueue = nullptr;
Preferences preferences;
std::array<char, notificationIdBytes> lastNotificationId{};
std::array<char, authorizationHeaderBytes> authorizationHeader{};
JsonDocument responseFilter;
esp_http_client_handle_t httpClient = nullptr;
AccountList accountList;
uint32_t lastListChangeMillis = 0;

void publishAccountList() {
    xQueueOverwrite(accountListQueue, &accountList);
}

void storeAccountList() {
    preferences.putBytes(accountListKey, &accountList, sizeof(accountList));
}

void restoreAccountList() {
    // A stored list of a different size comes from a build with another maxShownAccounts; start empty then.
    if (!preferences.isKey(accountListKey) || preferences.getBytesLength(accountListKey) != sizeof(accountList)) {
        return;
    }
    preferences.getBytes(accountListKey, &accountList, sizeof(accountList));
    if (accountList.count > maxShownAccounts) {
        accountList = AccountList{};
    }
}

bool isInAccountList(const AccountName& name) {
    const auto first = accountList.accounts.begin();
    return std::any_of(first, first + accountList.count, [&name](const AccountName& listed) {
        return strcasecmp(listed.data(), name.data()) == 0;
    });
}

// Appends name to the list, dropping the oldest entry when the list is full.
bool addToAccountList(const AccountName& name) {
    if (isInAccountList(name)) return false;

    if (accountList.count == maxShownAccounts) {
        std::rotate(accountList.accounts.begin(), accountList.accounts.begin() + 1, accountList.accounts.end());
        accountList.accounts.back() = name;
    } else {
        accountList.accounts[accountList.count] = name;
        accountList.count++;
    }
    return true;
}

void clearAccountListIfIdle() {
    if (clearAccountsAfterMinutes < 0 || accountList.count == 0) return;

    const uint32_t idleLimitMillis = static_cast<uint32_t>(clearAccountsAfterMinutes) * millisPerMinute;
    if (millis() - lastListChangeMillis >= idleLimitMillis) {
        LOG_INFO(logTag, "no new account for %" PRId32 " minutes, clearing the list", clearAccountsAfterMinutes);
        accountList = AccountList{};
        storeAccountList();
        publishAccountList();
    }
}

// Local accounts come without a domain; add it so the ticker always shows the full handle.
AccountName fullAccountName(const char* account) {
    AccountName name{};
    if (std::strchr(account, '@') == nullptr) {
        std::snprintf(name.data(), name.size(), "@%s@%s", account, mastodonHost);
    } else {
        std::snprintf(name.data(), name.size(), "@%s", account);
    }
    return name;
}

bool hasTag(JsonArrayConst tags, const char* wantedTag) {
    for (JsonObjectConst tag : tags) {
        if (strcasecmp(tag["name"] | "", wantedTag) == 0) {
            return true;
        }
    }
    return false;
}

bool hasAllRequiredTags(JsonArrayConst tags) {
    for (const char* tag : requiredTags) {
        if (!hasTag(tags, tag)) {
            return false;
        }
    }
    return true;
}

bool isAccountBlocked(const char* account) {
    for (const char* blockedAccount : blockedAccounts) {
        if (strcasecmp(account, blockedAccount) == 0) {
            return true;
        }
    }
    return false;
}

// Never show accounts from followers-only posts or direct messages.
bool isVisibleToEveryone(JsonObjectConst status) {
    const char* visibility = status["visibility"] | "";
    return std::strcmp(visibility, "public") == 0 || std::strcmp(visibility, "unlisted") == 0;
}

ErrorCode errorForStatus(int32_t statusCode) {
    switch (statusCode) {
        case HttpStatus_Unauthorized:
            return ErrorCode::HttpUnauthorized;
        case httpStatusTooManyRequests:
            return ErrorCode::HttpRateLimited;
        default:
            return ErrorCode::HttpUnexpectedStatus;
    }
}

// Streams the body of an open request into ArduinoJson, which accepts any type with read() and readBytes().
// Reading in chunks keeps the number of TLS reads low.
class HttpBodyReader {
public:
    explicit HttpBodyReader(esp_http_client_handle_t client) : client(client) {
    }

    int32_t read() {
        if (chunkPosition == chunkLength && !refill()) return endOfStream;

        const auto byte = static_cast<uint8_t>(chunk[chunkPosition]);
        chunkPosition++;
        return byte;
    }

    size_t readBytes(char* buffer, size_t length) {
        size_t copiedBytes = 0;
        while (copiedBytes < length) {
            const int32_t byte = read();
            if (byte == endOfStream) {
                break;
            }
            buffer[copiedBytes] = static_cast<char>(byte);
            copiedBytes++;
        }
        return copiedBytes;
    }

private:
    bool refill() {
        const int32_t receivedBytes = esp_http_client_read(client, chunk.data(), static_cast<int>(chunk.size()));
        if (receivedBytes <= 0) return false;

        chunkLength = static_cast<size_t>(receivedBytes);
        chunkPosition = 0;
        return true;
    }

    esp_http_client_handle_t client;
    std::array<char, responseChunkBytes> chunk{};
    size_t chunkLength = 0;
    size_t chunkPosition = 0;
};

// On error paths the original error matters more than a failing close, so its result is dropped.
void abortRequest() {
    static_cast<void>(esp_http_client_close(httpClient));
}

ErrorCode openRequest(const char* url) {
    if (esp_http_client_set_url(httpClient, url) != ESP_OK) return ErrorCode::HttpConnectFailed;

    if (esp_http_client_open(httpClient, 0) != ESP_OK) {
        abortRequest();
        return ErrorCode::HttpConnectFailed;
    }
    if (esp_http_client_fetch_headers(httpClient) < 0) {
        abortRequest();
        return ErrorCode::HttpConnectFailed;
    }
    const int32_t statusCode = esp_http_client_get_status_code(httpClient);
    if (statusCode != HttpStatus_Ok) {
        abortRequest();
        return errorForStatus(statusCode);
    }
    return ErrorCode::Ok;
}

struct FetchResult {
    ErrorCode error = ErrorCode::Ok;
    bool hasListChanged = false;
};

// Fetches new mention notifications and adds the authors of matching posts to the account list.
FetchResult fetchNewMatchingAccounts() {
    std::array<char, urlBufferBytes> url{};
    std::snprintf(url.data(), url.size(), "https://%s/api/v1/notifications?types%%5B%%5D=mention&limit=%" PRIu32 "%s%s",
            mastodonHost, mentionsPerRequest,
            lastNotificationId[0] == '\0' ? "" : "&since_id=", lastNotificationId.data());

    const ErrorCode openError = openRequest(url.data());
    if (openError != ErrorCode::Ok) {
        return {openError, {}};
    }

    HttpBodyReader body(httpClient);
    JsonDocument document;
    const DeserializationError jsonError =
            deserializeJson(document, body, DeserializationOption::Filter(responseFilter));
    const esp_err_t closeError = esp_http_client_close(httpClient);
    if (jsonError) {
        return {ErrorCode::JsonInvalid, {}};
    }
    if (closeError != ESP_OK) {
        return {ErrorCode::HttpConnectFailed, {}};
    }

    const JsonArrayConst notifications = document.as<JsonArrayConst>();
    if (notifications.size() == 0) {
        return {};
    }
    LOG_INFO(logTag, "%u new mention(s)", static_cast<unsigned>(notifications.size()));

    // Notifications come newest first: remember the newest id even if nothing matches.
    std::snprintf(lastNotificationId.data(), lastNotificationId.size(), "%s", notifications[0]["id"] | "");
    preferences.putString(lastIdKey, lastNotificationId.data());

    // Oldest first, so that the newest account ends up at the end of the list.
    FetchResult result;
    for (size_t i = notifications.size(); i > 0; i--) {
        const JsonObjectConst status = notifications[i - 1]["status"];
        if (status.isNull() || !isVisibleToEveryone(status) || !hasAllRequiredTags(status["tags"])) {
            continue;
        }
        const char* account = status["account"]["acct"] | "";
        if (account[0] == '\0') {
            continue;
        }
        if (isAccountBlocked(account)) {
            LOG_INFO(logTag, "skipped blocked account %s", account);
            continue;
        }
        const AccountName name = fullAccountName(account);
        if (addToAccountList(name)) {
            LOG_INFO(logTag, "new account: %s", name.data());
            result.hasListChanged = true;
        }
    }
    return result;
}

ErrorCode poll() {
    const ErrorCode wifiError = wifi::ensureConnected();
    if (wifiError != ErrorCode::Ok) {
        return wifiError;
    }
    const ErrorCode timeError = ntp::synchronize();
    if (timeError != ErrorCode::Ok) {
        return timeError;
    }

    const FetchResult result = fetchNewMatchingAccounts();
    if (result.hasListChanged) {
        lastListChangeMillis = millis();
        storeAccountList();
        publishAccountList();
    }
    return result.error;
}

void taskMain(void* /*unused*/) {
    TickType_t lastWakeTicks = xTaskGetTickCount();
    for (;;) {
        clearAccountListIfIdle();
        const ErrorCode error = poll();
        if (error != ErrorCode::Ok) {
            LOG_WARN(logTag, "poll failed: %s", toString(error));
        }
        LOG_DEBUG(logTag, "stack headroom %u bytes", static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
        vTaskDelayUntil(&lastWakeTicks, pdMS_TO_TICKS(pollIntervalMillis));
    }
}

} // namespace

ErrorCode begin() {
    accountListQueue = xQueueCreate(queueLength, sizeof(AccountList));
    if (accountListQueue == nullptr) {
        return ErrorCode::QueueCreateFailed;
    }
    if (!preferences.begin(preferencesNamespace, false)) {
        return ErrorCode::StorageUnavailable;
    }

    // Keep only the fields we need: each full notification is several KB.
    responseFilter[0]["id"] = true;
    responseFilter[0]["status"]["visibility"] = true;
    responseFilter[0]["status"]["account"]["acct"] = true;
    responseFilter[0]["status"]["tags"][0]["name"] = true;
    std::snprintf(authorizationHeader.data(), authorizationHeader.size(), "Bearer %s", mastodonToken);

    // One client for all polls: its buffers are allocated once here instead of on every request.
    std::array<char, urlBufferBytes> baseUrl{};
    std::snprintf(baseUrl.data(), baseUrl.size(), "https://%s/", mastodonHost);
    esp_http_client_config_t config{};
    config.url = baseUrl.data();
    config.cert_pem = rootCertificatePem;
    config.timeout_ms = httpTimeoutMillis;
    config.buffer_size = httpReceiveBufferBytes;
    httpClient = esp_http_client_init(&config);
    if (httpClient == nullptr) {
        return ErrorCode::HttpInitFailed;
    }
    const bool areHeadersSet =
            esp_http_client_set_header(httpClient, "Authorization", authorizationHeader.data()) == ESP_OK &&
            esp_http_client_set_header(httpClient, "Accept", "application/json") == ESP_OK;
    if (!areHeadersSet) {
        return ErrorCode::HttpInitFailed;
    }

    if (preferences.isKey(lastIdKey)) {
        preferences.getString(lastIdKey, lastNotificationId.data(), lastNotificationId.size());
    }
    // The idle timer for clearing the list starts again with every boot.
    restoreAccountList();
    lastListChangeMillis = millis();
    publishAccountList();

    const BaseType_t taskCreated =
            xTaskCreatePinnedToCore(taskMain, taskName, taskStackBytes, nullptr, taskPriority, nullptr, taskCore);
    if (taskCreated != pdPASS) {
        return ErrorCode::TaskCreateFailed;
    }
    return ErrorCode::Ok;
}

std::optional<AccountList> takeAccountList() {
    if (accountListQueue == nullptr) return std::nullopt;

    AccountList list;
    if (xQueueReceive(accountListQueue, &list, 0) != pdTRUE) {
        return std::nullopt;
    }
    return list;
}

} // namespace dotmatrix::mastodon
