#include "ota.h"
#include "boot_guard.h"
#include <atomic>

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_ota_ops.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <mbedtls/base64.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <mbedtls/version.h>
#include <cstring>
#include <ctime>

namespace {
constexpr char kRepo[] = "voltex-at/Dashboard-";
constexpr char kReleaseBase[] = "https://github.com/voltex-at/Dashboard-/releases/";
constexpr char kManifestUrl[] = "https://github.com/voltex-at/Dashboard-/releases/latest/download/ota.json";
constexpr size_t kMaxManifest = 4096;
constexpr uint32_t kDownloadLimitMs = 300000;
constexpr uint16_t kSocketTimeoutMs = 10000;
constexpr uint32_t kCheckLimitMs = 60000;

struct Version {
    uint32_t number[3] = {};
};

struct Manifest {
    char version[24] = {};
    char url[256] = {};
    size_t size = 0;
    uint8_t digest[32] = {};
};

enum Command : uint8_t { None, Check, Install };
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
TaskHandle_t worker = nullptr;
std::atomic<uint32_t> workerPulse{0};
OtaStatus state;
Command requested = None;
Manifest candidate;
const char* currentVersion = nullptr;
const char* targetBoard = nullptr;
const char* trustedCa = nullptr;
const char* signingKey = nullptr;

bool parseVersion(const char* p, Version& v) {
    if (!p) return false;
    for (unsigned i = 0; i < 3; ++i) {
        if (*p < '0' || *p > '9') return false;
        if (*p == '0' && p[1] >= '0' && p[1] <= '9') return false;
        uint32_t n = 0;
        do {
            n = n * 10u + static_cast<uint32_t>(*p++ - '0');
            if (n > 99999u) return false;
        } while (*p >= '0' && *p <= '9');
        v.number[i] = n;
        if (i < 2 && *p++ != '.') return false;
    }
    return *p == '\0';
}
bool newer(const Version& a, const Version& b) {
    for (unsigned i = 0; i < 3; ++i) {
        if (a.number[i] != b.number[i]) return a.number[i] > b.number[i];
    }
    return false;
}
bool boardToken(const char* p) {
    if (!p || !*p) return false;
    size_t n = 0;
    for (; *p; ++p, ++n) {
        const char c = *p;
        if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
            !(c >= '0' && c <= '9') && c != '_' && c != '-' && c != '.') return false;
    }
    return n <= 63;
}
bool starts(const char* p, const char* prefix) {
    return p && strncmp(p, prefix, strlen(prefix)) == 0;
}
bool allowedUrl(const String& url) {
    // Match origins with an explicit slash to prevent userinfo/host suffix tricks.
    if (url.length() > 8192) return false;
    for (size_t i = 0; i < url.length(); ++i) {
        if (url[i] <= 0x20 || url[i] == 0x7f || url[i] == '\\') return false;
    }
    return starts(url.c_str(), kReleaseBase) ||
           starts(url.c_str(), "https://release-assets.githubusercontent.com/") ||
           starts(url.c_str(), "https://objects.githubusercontent.com/") ||
           starts(url.c_str(), "https://github-releases.githubusercontent.com/");
}

void setState(OtaState next, const char* message, uint8_t progress = 0,
              const char* version = nullptr) {
    portENTER_CRITICAL(&lock);
    state.state = next;
    state.progress = progress;
    snprintf(state.message, sizeof(state.message), "%s", message);
    if (version) snprintf(state.availableVersion, sizeof(state.availableVersion), "%s", version);
    portEXIT_CRITICAL(&lock);
}
void fail(const char* message) {
    setState(OtaState::Error, message, 0, "");
}

bool startGet(HTTPClient& http, WiFiClientSecure& client, const char* initialUrl, int& status) {
    status=0;
    String url(initialUrl);
    const char* headers[] = {"Location", "Content-Encoding"};
    for (unsigned hop = 0; hop <= 4; ++hop) {
        if (!allowedUrl(url)) return false;
        client.setCACert(trustedCa);
        http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
        http.setConnectTimeout(kSocketTimeoutMs);
        http.setTimeout(kSocketTimeoutMs);
        http.setReuse(false);
        if (!http.begin(client, url)) return false;
        http.collectHeaders(headers, 2);
        // Keep the response body unencoded. OTA writes bytes directly to flash.
        http.addHeader("Accept-Encoding", "identity");
        int code = http.GET();
        status=code;
        if (code == HTTP_CODE_OK) {
            String encoding = http.header("Content-Encoding");
            return encoding.length() == 0 || encoding.equalsIgnoreCase("identity");
        }
        if (code != 301 && code != 302 && code != 303 && code != 307 && code != 308) return false;
        String next = http.header("Location");
        http.end();
        if (!allowedUrl(next)) return false;
        url = next;
    }
    return false;
}

int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1; // Canonical lower-case only.
}
bool decodeDigest(const char* hex, uint8_t out[32]) {
    if (!hex || strlen(hex) != 64) return false;
    for (size_t i = 0; i < 32; ++i) {
        int a = hexDigit(hex[i * 2]), b = hexDigit(hex[i * 2 + 1]);
        if (a < 0 || b < 0) return false;
        out[i] = static_cast<uint8_t>((a << 4) | b);
    }
    return true;
}

#if MBEDTLS_VERSION_MAJOR >= 3
#define DB_SHA256_START mbedtls_sha256_starts
#define DB_SHA256_UPDATE mbedtls_sha256_update
#define DB_SHA256_FINISH mbedtls_sha256_finish
#else
#define DB_SHA256_START mbedtls_sha256_starts_ret
#define DB_SHA256_UPDATE mbedtls_sha256_update_ret
#define DB_SHA256_FINISH mbedtls_sha256_finish_ret
#endif

bool verifySignature(const char* canonical, const char* signature) {
    if (!signature || strlen(signature) > 1024) return false;
    uint8_t binarySignature[768];
    size_t length = 0;
    if (mbedtls_base64_decode(binarySignature, sizeof(binarySignature), &length,
                reinterpret_cast<const unsigned char*>(signature), strlen(signature)) != 0) return false;
    uint8_t hash[32];
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    bool ok = DB_SHA256_START(&sha, 0) == 0 &&
              DB_SHA256_UPDATE(&sha, reinterpret_cast<const uint8_t*>(canonical), strlen(canonical)) == 0 &&
              DB_SHA256_FINISH(&sha, hash) == 0;
    mbedtls_sha256_free(&sha);
    if (!ok) return false;
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    // ECDSA release keys (P-256 recommended), no private key on device.
    ok = mbedtls_pk_parse_public_key(&pk, reinterpret_cast<const unsigned char*>(signingKey),
                                  strlen(signingKey) + 1) == 0 &&
         mbedtls_pk_can_do(&pk, MBEDTLS_PK_ECDSA) &&
         mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, hash, sizeof(hash), binarySignature, length) == 0;
    mbedtls_pk_free(&pk);
    return ok;
}

enum class ManifestResult { Invalid, Current, Newer };
ManifestResult parseManifest(const char* body, size_t length, Manifest& manifest) {
    JsonDocument doc;
    if (deserializeJson(doc, body, length) || !doc.is<JsonObject>()) return ManifestResult::Invalid;
    if (!doc["schema"].is<int>() || doc["schema"].as<int>() != 1) return ManifestResult::Invalid;
    const char* versionText = doc["version"] | "";
    const char* board = doc["board"] | "";
    const char* url = doc["url"] | "";
    const char* digest = doc["sha256"] | "";
    const char* signature = doc["signature"] | "";
    if (!doc["size"].is<uint32_t>()) return ManifestResult::Invalid;
    uint32_t size = doc["size"].as<uint32_t>();
    Version remote, local;
    if (!parseVersion(versionText, remote) || !parseVersion(currentVersion, local) ||
        !boardToken(board) || strcmp(board, targetBoard) != 0 || size == 0 ||
        !decodeDigest(digest, manifest.digest)) return ManifestResult::Invalid;

    if (doc["repo"].is<const char*>() && strcmp(doc["repo"].as<const char*>(), kRepo)) return ManifestResult::Invalid;
    // Bind asset to this exact public repository and release version.
    char expectedUrl[256];
    snprintf(expectedUrl, sizeof(expectedUrl), "%sdownload/v%s/firmware.bin", kReleaseBase, versionText);
    if (strcmp(url, expectedUrl) != 0) return ManifestResult::Invalid;

    const esp_partition_t* next = esp_ota_get_next_update_partition(nullptr);
    if (!next || size > next->size) return ManifestResult::Invalid;

    char canonical[512];
    int written = snprintf(canonical, sizeof(canonical),
        "schema=1\nrepo=%s\nversion=%s\nboard=%s\nsize=%lu\nsha256=%s\nurl=%s\n",
        kRepo, versionText, board, static_cast<unsigned long>(size), digest, url);
    if (written < 0 || static_cast<size_t>(written) >= sizeof(canonical) ||
        !verifySignature(canonical, signature)) return ManifestResult::Invalid;
    if (!newer(remote, local)) return ManifestResult::Current;
    snprintf(manifest.version, sizeof(manifest.version), "%s", versionText);
    snprintf(manifest.url, sizeof(manifest.url), "%s", url);
    manifest.size = size;
    return ManifestResult::Newer;
}

// Fail closed if SNTP has not supplied a usable date for X.509 validation.
bool waitForClock() {
    const uint32_t started=millis();
    while (time(nullptr)<1704067200) {
        if (WiFi.status()!=WL_CONNECTED || millis()-started>=20000) return false;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    return true;
}

void checkForUpdate() {
    if (WiFi.status() != WL_CONNECTED) return fail("Connect Wi-Fi to check for updates.");
    WiFiClientSecure client;
    HTTPClient http;
    if (time(nullptr)<1704067200) setState(OtaState::Checking,"Waiting for network time.");
    if (!waitForClock()) return fail("Clock not synced. Check internet and NTP, then retry.");
    setState(OtaState::Checking,"Checking GitHub Releases.");
    int code=0;
    if (!startGet(http, client, kManifestUrl, code)) {
        http.end();
        if (code==404) return fail("No ota.json in the latest public GitHub release.");
        if (code<0) return fail("GitHub HTTPS failed. Check time, network and CA.");
        return fail("GitHub manifest request failed or redirect refused.");
    }
    int length = http.getSize();
    if (length <= 0 || static_cast<size_t>(length) > kMaxManifest) {
        http.end();
        return fail("Manifest size is invalid or unknown.");
    }
    static char body[kMaxManifest + 1];  // Single OTA worker. Keep TLS stack space free.
    auto* stream = http.getStreamPtr();
    size_t offset = 0;
    uint32_t started = millis();
    if (!stream) { http.end(); return fail("Manifest stream unavailable."); }
    while (offset < static_cast<size_t>(length) && millis() - started < kCheckLimitMs) {
        if (stream->available() > 0) {
            int read = stream->read(reinterpret_cast<uint8_t*>(body + offset),
                                   static_cast<size_t>(length) - offset);
            if (read > 0) offset += static_cast<size_t>(read);
        } else if (!client.connected()) {
            break;
        } else {
            vTaskDelay(pdMS_TO_TICKS(20));
        }
    }
    http.end();
    if (offset != static_cast<size_t>(length)) return fail("Incomplete update manifest.");
    Manifest fresh;
    const ManifestResult result = parseManifest(body, offset, fresh);
    if (result == ManifestResult::Invalid) return fail("Manifest signature, board or data invalid.");
    if (result == ManifestResult::Current) {
        setState(OtaState::UpToDate, "No newer signed update.", 0, "");
        return;
    }
    candidate = fresh;
    setState(OtaState::Available, "New signed firmware; confirm to install.", 0, fresh.version);
}

void installUpdate() {
    if (WiFi.status() != WL_CONNECTED) return fail("Wi-Fi disconnected.");
    const auto* part = esp_ota_get_next_update_partition(nullptr);
    const auto* running = esp_ota_get_running_partition();
    if (!part || !running || part->address == running->address || candidate.size > part->size)
        return fail("No compatible inactive app slot.");
    WiFiClientSecure client;
    HTTPClient http;
    int code=0;
    if (!startGet(http, client, candidate.url, code)) {
        http.end(); return fail(code==404?"No firmware.bin for this version.":"Could not fetch verified HTTPS image.");
    }
    int size = http.getSize();
    auto* stream = http.getStreamPtr();
    if (!stream || size <= 0 || static_cast<size_t>(size) != candidate.size) {
        http.end(); return fail("Image length does not match signed manifest.");
    }
    esp_ota_handle_t handle;
    if (esp_ota_begin(part, candidate.size, &handle) != ESP_OK) {
        http.end(); return fail("Cannot open inactive app slot.");
    }
    uint8_t buffer[2048];
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    bool ok = DB_SHA256_START(&sha, 0) == 0;
    size_t received = 0;
    uint32_t started = millis();
    uint8_t previousProgress = 0;
    while (ok && received < candidate.size && millis() - started < kDownloadLimitMs) {
        size_t remaining = candidate.size - received;
        size_t limit = remaining < sizeof(buffer) ? remaining : sizeof(buffer);
        if (stream->available() > 0) {
            int count = stream->read(buffer, limit);
            if (count < 0) { ok = false; break; }
            if (count == 0) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
            size_t n = static_cast<size_t>(count);
            ok = DB_SHA256_UPDATE(&sha, buffer, n) == 0 &&
                 esp_ota_write(handle, buffer, n) == ESP_OK;
            if (!ok) break;
            received += n;
            uint8_t progress = static_cast<uint8_t>(received * 100ULL / candidate.size);
            if (progress != previousProgress) {
                setState(OtaState::Downloading, "Downloading to inactive slot.", progress);
                previousProgress = progress;
            }
        } else if (!client.connected()) {
            break;
        } else {
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        taskYIELD();
    }
    http.end();
    uint8_t hash[32];
    ok = ok && received == candidate.size && DB_SHA256_FINISH(&sha, hash) == 0 &&
         memcmp(hash, candidate.digest, sizeof(hash)) == 0;
    mbedtls_sha256_free(&sha);
    if (!ok) {
        esp_ota_abort(handle);
        return fail("Incomplete or corrupt image; existing firmware retained.");
    }
    // ESP-IDF validates the ESP app image before selecting it for boot.
    if (esp_ota_end(handle) != ESP_OK) return fail("ESP app image validation failed.");
    if (esp_ota_set_boot_partition(part) != ESP_OK) return fail("Cannot select new boot slot.");
    setState(OtaState::ReadyToReboot, "Verified firmware ready. Restart when stationary.", 100);
}

void workerLoop(void*) {
    for (;;) {
        workerPulse.store(millis());
        if(!ulTaskNotifyTake(pdTRUE,boot_guard_pending()?pdMS_TO_TICKS(100):portMAX_DELAY))continue;
        portENTER_CRITICAL(&lock);
        Command command = requested;
        requested = None;
        portEXIT_CRITICAL(&lock);
        if (command == Check) checkForUpdate();
        else if (command == Install) installUpdate();
    }
}
} // namespace

bool ota_worker_ready(){
    const auto t=workerPulse.load();
    return t&&uint32_t(millis()-t)<=500;
}

bool ota_init(const char* runningVersion, const char* boardId,
              const char* caPem, const char* signingPublicKeyPem) {
    if (worker) return true;
    Version v;
    if (!parseVersion(runningVersion, v) || !boardToken(boardId)) {
        setState(OtaState::Disabled, "OTA unavailable: invalid firmware version/board.");
        return false;
    }
    if (!starts(caPem, "-----BEGIN CERTIFICATE-----") || !starts(signingPublicKeyPem, "-----BEGIN PUBLIC KEY-----")) {
        setState(OtaState::Disabled, "OTA unavailable: trusted CA/public key not provisioned.");
        return false;
    }
    currentVersion = runningVersion;
    targetBoard = boardId;
    trustedCa = caPem;
    signingKey = signingPublicKeyPem;
    if (xTaskCreate(workerLoop, "dashboard-ota", 16384, nullptr, 1, &worker) != pdPASS) {
        worker = nullptr;
        setState(OtaState::Disabled, "OTA task allocation failed.");
        return false;
    }
    setState(OtaState::Idle, "Check manually while stationary.");
    return true;
}

bool ota_request_check() {
    if (!worker) return false;
    portENTER_CRITICAL(&lock);
    bool ok = requested == None && (state.state == OtaState::Idle ||
        state.state == OtaState::UpToDate || state.state == OtaState::Available ||
        state.state == OtaState::Error);
    if (ok) {
        state = OtaStatus{};
        state.state = OtaState::Checking;
        snprintf(state.message, sizeof(state.message), "%s", "Checking for signed updates.");
        requested = Check;
    }
    portEXIT_CRITICAL(&lock);
    if (ok) xTaskNotifyGive(worker);
    return ok;
}

bool ota_request_install(bool parkedAndPowered) {
    if (!worker || !parkedAndPowered) return false;
    portENTER_CRITICAL(&lock);
    bool ok = requested == None && state.state == OtaState::Available;
    if (ok) {
        state.progress = 0;
        state.state = OtaState::Downloading;
        snprintf(state.message, sizeof(state.message), "%s", "Starting verified download.");
        requested = Install;
    }
    portEXIT_CRITICAL(&lock);
    if (ok) xTaskNotifyGive(worker);
    return ok;
}

OtaStatus ota_status() {
    portENTER_CRITICAL(&lock);
    OtaStatus snapshot = state;
    portEXIT_CRITICAL(&lock);
    return snapshot;
}

bool ota_request_reboot(bool parkedAndPowered) {
    if (!parkedAndPowered || ota_status().state != OtaState::ReadyToReboot) return false;
    ESP.restart();
    return true;
}

bool ota_mark_healthy() {
    const esp_partition_t* running = esp_ota_get_running_partition();
    if (!running) return false;
    esp_ota_img_states_t imageState;
    const esp_err_t result = esp_ota_get_state_partition(running, &imageState);
    if (result == ESP_ERR_NOT_FOUND) return true; // First USB install may have no OTA entry.
    if (result != ESP_OK) return false;
    if (imageState == ESP_OTA_IMG_PENDING_VERIFY)
        return esp_ota_mark_app_valid_cancel_rollback() == ESP_OK;
    return imageState != ESP_OTA_IMG_INVALID && imageState != ESP_OTA_IMG_ABORTED;
}
