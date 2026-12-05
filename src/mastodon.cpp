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
// Task notification bits for requestClear()
constexpr uint32_t clearRequestBit = 1U << 0;
constexpr uint32_t forgetRequestBit = 1U << 1;
// Task notification bit for requestListStored()
constexpr uint32_t listRequestBit = 1U << 2;
// Task notification bits for requestBlock()/requestUnblock() and requestListBlocked()
constexpr uint32_t blockRequestBit = 1U << 3;
constexpr uint32_t listBlockedRequestBit = 1U << 4;
constexpr const char* blockedListKey = "blocked";
// Block and unblock requests typed in a row; more than this before the task gets to them are rejected.
constexpr UBaseType_t blockRequestQueueLength = 4;
static_assert(clearAccountsAfterMinutes < 0 || clearAccountsAfterMinutes <= UINT32_MAX / millisPerMinute,
        "clearAccountsAfterMinutes must fit into the millis() range");

QueueHandle_t accountListQueue = nullptr;
TaskHandle_t taskHandle = nullptr;
Preferences preferences;
std::array<char, notificationIdBytes> lastNotificationId{};
std::array<char, authorizationHeaderBytes> authorizationHeader{};
JsonDocument responseFilter;
esp_http_client_handle_t httpClient = nullptr;
AccountList accountList;
uint32_t lastListChangeMillis = 0;

enum class BlockAction : uint8_t { Block, Unblock };

struct BlockRequest {
    BlockAction action = BlockAction::Block;
    AccountName account{};
};

QueueHandle_t blockRequestQueue = nullptr;
// Only touched by the task.
BlockedAccountList blockedList;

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

// Make sure to have a full username if required
// Accounts on the same domain don't have the domain ending in their name
// Is ignored if short names are
AccountName fullAccountName(const char* account) {
    AccountName name{};
    if (excludeDomainPart) {
        const char* domainSeparator = std::strchr(account, '@');
        const int usernameLength = domainSeparator == nullptr ? static_cast<int>(std::strlen(account))
                                                               : static_cast<int>(domainSeparator - account);
        std::snprintf(name.data(), name.size(), "@%.*s", usernameLength, account);
    } else if (std::strchr(account, '@') == nullptr) {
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

void logMention(JsonObjectConst status, const char* account, bool matchesTags) {
    std::array<char, 128> tagList{};
    size_t used = 0;
    const JsonArrayConst tags = status["tags"];
    for (JsonObjectConst tag : tags) {
        if (used >= tagList.size() - 1) {
            break;
        }
        const int written = std::snprintf(tagList.data() + used, tagList.size() - used, "%s#%s",
                used == 0 ? "" : " ", tag["name"] | "");
        if (written < 0) {
            break;
        }
        used += static_cast<size_t>(written);
    }
    LOG_INFO(logTag, "mention from %s (%s) tags [%s] -> %s", account, status["visibility"] | "?", tagList.data(),
            matchesTags ? "matches" : "does not match");
}

// Brings a typed account into the form of Mastodon's acct field: no leading "@", and no domain for local accounts.
std::optional<AccountName> normalizeAccount(const char* account) {
    if (account[0] == '@') {
        account++;
    }
    size_t length = std::strlen(account);
    const size_t hostLength = std::strlen(mastodonHost);
    if (length > hostLength + 1 && account[length - hostLength - 1] == '@' &&
            strcasecmp(account + length - hostLength, mastodonHost) == 0) {
        length -= hostLength + 1;
    }
    if (length == 0 || length >= accountBufferBytes || account[0] == '@') {
        return std::nullopt;
    }
    AccountName name{};
    std::memcpy(name.data(), account, length);
    return name;
}

AccountName* findBlocked(const char* account) {
    const auto first = blockedList.accounts.begin();
    const auto last = first + blockedList.count;
    const auto found = std::find_if(first, last, [account](const AccountName& blocked) {
        return strcasecmp(blocked.data(), account) == 0;
    });
    return found == last ? nullptr : &*found;
}

bool isAccountBlocked(const char* account) {
    return findBlocked(account) != nullptr;
}

// Only the used entries are stored, so the list survives a change of maxBlockedAccounts.
void storeBlockedList() {
    if (blockedList.count == 0) {
        static_cast<void>(preferences.remove(blockedListKey));
        return;
    }
    const size_t bytes = blockedList.count * sizeof(AccountName);
    if (preferences.putBytes(blockedListKey, blockedList.accounts.data(), bytes) != bytes) {
        LOG_WARN(logTag, "could not store the blocked list");
    }
}

void restoreBlockedList() {
    if (!preferences.isKey(blockedListKey)) return;

    const size_t storedBytes = preferences.getBytesLength(blockedListKey);
    if (storedBytes % sizeof(AccountName) != 0) {
        LOG_WARN(logTag, "stored blocked list has an invalid size, ignored");
        return;
    }
    const size_t storedCount = storedBytes / sizeof(AccountName);
    if (storedCount > maxBlockedAccounts) {
        LOG_WARN(logTag, "stored blocked list has %u entries, only the first %u are used",
                static_cast<unsigned>(storedCount), static_cast<unsigned>(maxBlockedAccounts));
    }
    blockedList.count = static_cast<uint8_t>(std::min<size_t>(storedCount, maxBlockedAccounts));
    preferences.getBytes(blockedListKey, blockedList.accounts.data(), blockedList.count * sizeof(AccountName));
    for (uint8_t i = 0; i < blockedList.count; i++) {
        blockedList.accounts[i].back() = '\0';
    }
}

bool removeFromAccountList(const AccountName& name) {
    const auto first = accountList.accounts.begin();
    const auto last = first + accountList.count;
    const auto found = std::find_if(first, last, [&name](const AccountName& listed) {
        return strcasecmp(listed.data(), name.data()) == 0;
    });
    if (found == last) return false;

    std::move(found + 1, last, found);
    accountList.count--;
    accountList.accounts[accountList.count] = AccountName{};
    return true;
}

void blockAccount(const AccountName& account) {
    if (isAccountBlocked(account.data())) {
        LOG_INFO(logTag, "%s is already blocked", account.data());
        return;
    }
    if (blockedList.count == maxBlockedAccounts) {
        LOG_WARN(logTag, "blocked list is full (%u entries), %s not blocked", static_cast<unsigned>(maxBlockedAccounts),
                account.data());
        return;
    }
    blockedList.accounts[blockedList.count] = account;
    blockedList.count++;
    storeBlockedList();
    LOG_INFO(logTag, "blocked %s", account.data());

    const AccountName shownName = fullAccountName(account.data());
    if (removeFromAccountList(shownName)) {
        storeAccountList();
        publishAccountList();
        LOG_INFO(logTag, "removed %s from the shown accounts", shownName.data());
    }
}

void unblockAccount(const AccountName& account) {
    AccountName* const found = findBlocked(account.data());
    if (found == nullptr) {
        LOG_INFO(logTag, "%s is not blocked", account.data());
        return;
    }
    const auto last = blockedList.accounts.begin() + blockedList.count;
    std::move(found + 1, last, found);
    blockedList.count--;
    blockedList.accounts[blockedList.count] = AccountName{};
    storeBlockedList();
    LOG_INFO(logTag, "unblocked %s", account.data());
}

void handleBlockRequests() {
    BlockRequest request;
    while (xQueueReceive(blockRequestQueue, &request, 0) == pdTRUE) {
        if (request.action == BlockAction::Block) {
            blockAccount(request.account);
        } else {
            unblockAccount(request.account);
        }
    }
}

void logBlockedList() {
    LOG_INFO(logTag, "blocked accounts: %u of %u", static_cast<unsigned>(blockedList.count),
            static_cast<unsigned>(maxBlockedAccounts));
    for (uint8_t i = 0; i < blockedList.count; i++) {
        LOG_INFO(logTag, "  %u: %s", static_cast<unsigned>(i + 1), blockedList.accounts[i].data());
    }
}

bool sendBlockRequest(BlockAction action, const char* account) {
    if (taskHandle == nullptr || blockRequestQueue == nullptr) return false;

    const std::optional<AccountName> name = normalizeAccount(account);
    if (!name) return false;

    const BlockRequest request{action, *name};
    if (xQueueSend(blockRequestQueue, &request, 0) != pdTRUE) return false;

    xTaskNotify(taskHandle, blockRequestBit, eSetBits);
    return true;
}

// Public and unlisted posts are always allowed; followers-only ("private") and direct posts only with
// allowPrivateMentions.
bool isVisibilityAllowed(JsonObjectConst status) {
    const char* visibility = status["visibility"] | "";
    if (std::strcmp(visibility, "public") == 0 || std::strcmp(visibility, "unlisted") == 0) {
        return true;
    }
    return allowPrivateMentions &&
            (std::strcmp(visibility, "private") == 0 || std::strcmp(visibility, "direct") == 0);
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

    if (mastodonDebug) {
        LOG_INFO(logTag, "polling mentions since id '%s'", lastNotificationId.data());
    }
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
        if (mastodonDebug) {
            LOG_INFO(logTag, "no new mentions");
        }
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
        if (status.isNull()) {
            continue;
        }
        const char* account = status["account"]["acct"] | "";
        const bool matchesTags = hasAllRequiredTags(status["tags"]);
        if (mastodonDebug) {
            logMention(status, account, matchesTags);
        }
        // mastodonDebug only adds log output; it never changes which accounts are shown.
        if (!isVisibilityAllowed(status) || !matchesTags) {
            continue;
        }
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

// Logs what is in flash (not the RAM copy), so the output shows what survives a reboot.
void logStoredData() {
    std::array<char, notificationIdBytes> storedId{};
    if (preferences.isKey(lastIdKey)) {
        preferences.getString(lastIdKey, storedId.data(), storedId.size());
    }
    LOG_INFO(logTag, "stored last mention id: '%s'", storedId.data());

    if (!preferences.isKey(accountListKey)) {
        LOG_INFO(logTag, "stored account list: none");
        return;
    }
    const size_t storedBytes = preferences.getBytesLength(accountListKey);
    if (storedBytes != sizeof(AccountList)) {
        LOG_INFO(logTag, "stored account list: %u bytes, expected %u (other maxShownAccounts?), ignored",
                static_cast<unsigned>(storedBytes), static_cast<unsigned>(sizeof(AccountList)));
        return;
    }
    // Static: the list is over 1 KB and would otherwise sit on the task stack that the TLS handshake needs.
    static AccountList storedList;
    preferences.getBytes(accountListKey, &storedList, sizeof(storedList));
    if (storedList.count > maxShownAccounts) {
        LOG_INFO(logTag, "stored account list: invalid count %u, ignored", static_cast<unsigned>(storedList.count));
        return;
    }
    LOG_INFO(logTag, "stored account list: %u of %u", static_cast<unsigned>(storedList.count),
            static_cast<unsigned>(maxShownAccounts));
    for (uint8_t i = 0; i < storedList.count; i++) {
        AccountName& name = storedList.accounts[i];
        name.back() = '\0';
        LOG_INFO(logTag, "  %u: %s", static_cast<unsigned>(i + 1), name.data());
    }

    if (clearAccountsAfterMinutes >= 0 && accountList.count > 0) {
        LOG_INFO(logTag, "list is cleared after %" PRId32 " idle minutes, idle for %" PRIu32, clearAccountsAfterMinutes,
                (millis() - lastListChangeMillis) / millisPerMinute);
    }
}

// Runs on the task, so the list and the preferences are only touched from here.
// Returns true if the next poll should start right away.
bool handleRequests(uint32_t requestBits) {
    if ((requestBits & blockRequestBit) != 0) {
        handleBlockRequests();
    }

    const bool isForgetRequested = (requestBits & forgetRequestBit) != 0;
    if ((requestBits & (clearRequestBit | forgetRequestBit)) != 0) {
        accountList = AccountList{};
        lastListChangeMillis = millis();
        storeAccountList();
        publishAccountList();
        if (isForgetRequested) {
            lastNotificationId[0] = '\0';
            static_cast<void>(preferences.remove(lastIdKey));
            LOG_INFO(logTag, "account list cleared and last mention forgotten, polling now");
        } else {
            LOG_INFO(logTag, "account list cleared");
        }
    }

    if ((requestBits & listRequestBit) != 0) {
        logStoredData();
    }
    if ((requestBits & listBlockedRequestBit) != 0) {
        logBlockedList();
    }
    return isForgetRequested;
}

// Sleeps until the next poll is due, handling clear requests that arrive meanwhile.
void waitForNextPoll(TickType_t pollStartTicks) {
    const TickType_t intervalTicks = pdMS_TO_TICKS(pollIntervalMillis);
    for (;;) {
        const TickType_t elapsedTicks = xTaskGetTickCount() - pollStartTicks;
        if (elapsedTicks >= intervalTicks) return;

        uint32_t requestBits = 0;
        if (xTaskNotifyWait(0, UINT32_MAX, &requestBits, intervalTicks - elapsedTicks) != pdTRUE) return;
        if (handleRequests(requestBits)) return;
    }
}

void taskMain(void* /*unused*/) {
    for (;;) {
        const TickType_t pollStartTicks = xTaskGetTickCount();
        // Requests that arrived while the previous poll was running.
        uint32_t requestBits = 0;
        if (xTaskNotifyWait(0, UINT32_MAX, &requestBits, 0) == pdTRUE) {
            static_cast<void>(handleRequests(requestBits));
        }
        clearAccountListIfIdle();
        const ErrorCode error = poll();
        if (error != ErrorCode::Ok) {
            LOG_WARN(logTag, "poll failed: %s", toString(error));
        }
        LOG_DEBUG(logTag, "stack headroom %u bytes", static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
        waitForNextPoll(pollStartTicks);
    }
}

} // namespace

ErrorCode begin() {
    accountListQueue = xQueueCreate(queueLength, sizeof(AccountList));
    blockRequestQueue = xQueueCreate(blockRequestQueueLength, sizeof(BlockRequest));
    if (accountListQueue == nullptr || blockRequestQueue == nullptr) {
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
    restoreBlockedList();
    lastListChangeMillis = millis();
    publishAccountList();

    const BaseType_t taskCreated =
            xTaskCreatePinnedToCore(taskMain, taskName, taskStackBytes, nullptr, taskPriority, &taskHandle, taskCore);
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

void requestClear(bool forgetLastMention) {
    if (taskHandle == nullptr) return;

    xTaskNotify(taskHandle, forgetLastMention ? forgetRequestBit : clearRequestBit, eSetBits);
}

void requestListStored() {
    if (taskHandle == nullptr) return;

    xTaskNotify(taskHandle, listRequestBit, eSetBits);
}

bool requestBlock(const char* account) {
    return sendBlockRequest(BlockAction::Block, account);
}

bool requestUnblock(const char* account) {
    return sendBlockRequest(BlockAction::Unblock, account);
}

void requestListBlocked() {
    if (taskHandle == nullptr) return;

    xTaskNotify(taskHandle, listBlockedRequestBit, eSetBits);
}

} // namespace dotmatrix::mastodon
