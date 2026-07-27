#include "SourceTxUpdateTransport.h"

#include "Config.h"

#if SOURCETX_WIFI_UPDATE

#include <Update.h>
#include <esp_http_client.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "FirmwareInfo.h"
#include "Debug.h"
#include "SourceTxUpdateKey.h"
#include "SourceTxUpdateTlsRoots.h"

namespace {

constexpr char MANIFEST_URL[] =
    "https://github.com/DrMeowy/SourceTX-Updates/releases/latest/download/stable.json";
constexpr char RELEASE_ASSET_PREFIX[] =
    "https://github.com/DrMeowy/SourceTX-Updates/releases/download/";
constexpr char PRODUCT_NAME[] = "SourceTX";
constexpr char HARDWARE_ID[] = "sourcetx-s3-st7796-ft6x36";
constexpr size_t MAX_MANIFEST_BYTES = 2048;
constexpr size_t MAX_SIGNATURE_BYTES = 96;
constexpr size_t MAX_FIRMWARE_BYTES = 1900544;
constexpr uint32_t NETWORK_TIMEOUT_MS = 18000;
constexpr char USER_AGENT[] = "SourceTX/" SOURCETX_FIRMWARE_VERSION;

enum class DownloadTarget : uint8_t {
    BUFFER,
    FIRMWARE
};

struct DownloadContext {
    DownloadTarget target = DownloadTarget::BUFFER;
    uint8_t *buffer = nullptr;
    size_t capacity = 0;
    size_t expected = 0;
    size_t received = 0;
    mbedtls_sha256_context *sha = nullptr;
    SourceTxUpdateProgressFn progress = nullptr;
    bool failed = false;
    bool flashWriteFailed = false;
};

void setError(char *error, size_t errorSize, const char *message) {
    if (error == nullptr || errorSize == 0) return;
    snprintf(error, errorSize, "%s", message != nullptr ? message : "Error");
}

bool syncSecureClock(SourceTxUpdateStatusFn status) {
    const time_t now = time(nullptr);
    if (now >= 1704067200) return true;
    if (status != nullptr) status("Synchronizing secure clock");
    configTime(0, 0, "time.cloudflare.com", "time.google.com", "pool.ntp.org");
    const uint32_t deadline = millis() + 12000U;
    while (time(nullptr) < 1704067200) {
        if ((int32_t)(millis() - deadline) >= 0) return false;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    return true;
}

bool extractString(
    const char *json,
    const char *key,
    char *output,
    size_t outputSize
) {
    if (json == nullptr || key == nullptr || output == nullptr ||
        outputSize == 0) {
        return false;
    }
    char marker[48];
    const int markerLength = snprintf(marker, sizeof(marker), "\"%s\"", key);
    if (markerLength <= 0 || (size_t)markerLength >= sizeof(marker)) return false;
    const char *position = strstr(json, marker);
    if (position == nullptr) return false;
    position = strchr(position + markerLength, ':');
    if (position == nullptr) return false;
    position = strchr(position + 1, '"');
    if (position == nullptr) return false;
    const char *end = strchr(position + 1, '"');
    if (end == nullptr || end <= position + 1) return false;
    const size_t length = (size_t)(end - position - 1);
    if (length >= outputSize) return false;
    memcpy(output, position + 1, length);
    output[length] = '\0';
    return true;
}

bool extractSize(const char *json, const char *key, size_t &value) {
    if (json == nullptr || key == nullptr) return false;
    char marker[48];
    const int markerLength = snprintf(marker, sizeof(marker), "\"%s\"", key);
    if (markerLength <= 0 || (size_t)markerLength >= sizeof(marker)) return false;
    const char *position = strstr(json, marker);
    if (position == nullptr) return false;
    position = strchr(position + markerLength, ':');
    if (position == nullptr) return false;
    const char *start = position + 1;
    while (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n') {
        start++;
    }
    char *end = nullptr;
    const unsigned long parsed = strtoul(start, &end, 10);
    if (end == start || parsed == 0) return false;
    value = (size_t)parsed;
    return true;
}

bool validHexDigest(const char *digest) {
    if (digest == nullptr || strlen(digest) != 64) return false;
    for (size_t i = 0; i < 64; i++) {
        const char c = digest[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
            return false;
        }
    }
    return true;
}

bool parseVersion(const char *text, int parts[3]) {
    if (text == nullptr || parts == nullptr) return false;
    parts[0] = parts[1] = parts[2] = 0;
    const char *cursor = text;
    int count = 0;
    while (count < 3) {
        if (*cursor < '0' || *cursor > '9') return false;
        int value = 0;
        do {
            value = value * 10 + (*cursor - '0');
            if (value > 999) return false;
            cursor++;
        } while (*cursor >= '0' && *cursor <= '9');
        parts[count++] = value;
        if (*cursor == '\0') break;
        if (*cursor != '.') return false;
        cursor++;
    }
    return count >= 2 && *cursor == '\0';
}

bool isNewerVersion(const char *candidate) {
    int available[3];
    int installed[3];
    if (!parseVersion(candidate, available) ||
        !parseVersion(SOURCETX_FIRMWARE_VERSION, installed)) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        if (available[i] != installed[i]) return available[i] > installed[i];
    }
    return false;
}

esp_err_t onHttpEvent(esp_http_client_event_t *event) {
    if (event == nullptr || event->event_id != HTTP_EVENT_ON_DATA ||
        event->data == nullptr || event->data_len <= 0) {
        return ESP_OK;
    }
    DownloadContext *context =
        static_cast<DownloadContext *>(event->user_data);
    if (context == nullptr || context->failed) return ESP_FAIL;
    const size_t length = (size_t)event->data_len;

    if (context->target == DownloadTarget::BUFFER) {
        if (context->buffer == nullptr ||
            length > context->capacity - context->received) {
            context->failed = true;
            return ESP_FAIL;
        }
        memcpy(context->buffer + context->received, event->data, length);
    } else {
        if (context->sha == nullptr || context->expected == 0 ||
            context->received > context->expected ||
            length > context->expected - context->received) {
            context->failed = true;
            return ESP_FAIL;
        }
        const size_t written = Update.write(
            static_cast<uint8_t *>(event->data),
            length
        );
        if (written != length) {
            context->failed = true;
            context->flashWriteFailed = true;
            return ESP_FAIL;
        }
        mbedtls_sha256_update(
            context->sha,
            static_cast<const uint8_t *>(event->data),
            length
        );
    }

    context->received += length;
    if (context->target == DownloadTarget::FIRMWARE &&
        context->progress != nullptr) {
        context->progress((uint8_t)(
            (context->received * 100U) / context->expected
        ));
    }
    return ESP_OK;
}

bool performDownload(
    const char *url,
    DownloadContext &context,
    const char *failureMessage,
    char *error,
    size_t errorSize
) {
    esp_http_client_config_t config = {};
    config.url = url;
    config.user_agent = USER_AGENT;
    config.method = HTTP_METHOD_GET;
    config.timeout_ms = (int)NETWORK_TIMEOUT_MS;
    config.disable_auto_redirect = false;
    config.max_redirection_count = 5;
    config.event_handler = onHttpEvent;
    config.user_data = &context;
    config.cert_pem = SOURCETX_UPDATE_TLS_ROOTS_PEM;
    config.buffer_size = 2048;
    config.buffer_size_tx = 512;

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == nullptr) {
        setError(error, errorSize, "Secure connection setup failed");
        return false;
    }
    const esp_err_t result = esp_http_client_perform(client);
    const int statusCode = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (result != ESP_OK || context.failed || statusCode != 200) {
        DEBUG_PRINTF(
            "[UPDATE] HTTPS failed: err=%s (0x%x), status=%d, bytes=%u\n",
            esp_err_to_name(result),
            (unsigned)result,
            statusCode,
            (unsigned)context.received
        );
    }

    if (context.flashWriteFailed) {
        setError(error, errorSize, "Firmware flash write failed");
        return false;
    }
    if (result != ESP_OK || context.failed || statusCode != 200) {
        setError(error, errorSize, failureMessage);
        return false;
    }
    return true;
}

void digestToHex(const uint8_t digest[32], char output[65]) {
    static const char HEX_DIGITS[] = "0123456789abcdef";
    for (size_t i = 0; i < 32; i++) {
        output[i * 2] = HEX_DIGITS[digest[i] >> 4];
        output[i * 2 + 1] = HEX_DIGITS[digest[i] & 0x0F];
    }
    output[64] = '\0';
}

bool verifySignature(
    const uint8_t digest[32],
    const uint8_t *signature,
    size_t signatureLength
) {
    mbedtls_pk_context key;
    mbedtls_pk_init(&key);
    const char *pem = SOURCETX_UPDATE_PUBLIC_KEY_PEM;
    const int parsed = mbedtls_pk_parse_public_key(
        &key,
        reinterpret_cast<const unsigned char *>(pem),
        strlen(pem) + 1
    );
    const int verified = parsed == 0
        ? mbedtls_pk_verify(
            &key,
            MBEDTLS_MD_SHA256,
            digest,
            32,
            signature,
            signatureLength
        )
        : parsed;
    mbedtls_pk_free(&key);
    return verified == 0;
}

bool validateManifest(
    const char *json,
    SourceTxUpdateManifest &manifest,
    char *error,
    size_t errorSize
) {
    char product[20];
    char hardware[48];
    size_t firmwareSize = 0;
    if (!extractString(json, "product", product, sizeof(product)) ||
        !extractString(json, "hardware", hardware, sizeof(hardware)) ||
        !extractString(json, "version", manifest.version,
            sizeof(manifest.version)) ||
        !extractString(json, "firmware_url", manifest.firmwareUrl,
            sizeof(manifest.firmwareUrl)) ||
        !extractString(json, "signature_url", manifest.signatureUrl,
            sizeof(manifest.signatureUrl)) ||
        !extractString(json, "sha256", manifest.sha256,
            sizeof(manifest.sha256)) ||
        !extractSize(json, "size", firmwareSize)) {
        setError(error, errorSize, "Update manifest fields are incomplete");
        return false;
    }
    if (strcmp(product, PRODUCT_NAME) != 0 ||
        strcmp(hardware, HARDWARE_ID) != 0) {
        setError(error, errorSize, "Update is for different hardware");
        return false;
    }
    if (!validHexDigest(manifest.sha256) ||
        firmwareSize > MAX_FIRMWARE_BYTES ||
        strncmp(manifest.firmwareUrl, RELEASE_ASSET_PREFIX,
            strlen(RELEASE_ASSET_PREFIX)) != 0 ||
        strncmp(manifest.signatureUrl, RELEASE_ASSET_PREFIX,
            strlen(RELEASE_ASSET_PREFIX)) != 0) {
        setError(error, errorSize, "Update manifest failed validation");
        return false;
    }
    manifest.firmwareSize = isNewerVersion(manifest.version)
        ? firmwareSize
        : 0;
    return true;
}

}  // namespace

bool SourceTxUpdateTransport_check(
    SourceTxUpdateManifest &manifest,
    SourceTxUpdateStatusFn status,
    char *error,
    size_t errorSize
) {
    if (!syncSecureClock(status)) {
        setError(error, errorSize, "Secure clock synchronization failed");
        return false;
    }
    if (status != nullptr) status("Downloading update manifest");
    char json[MAX_MANIFEST_BYTES + 1];
    DownloadContext context;
    context.buffer = reinterpret_cast<uint8_t *>(json);
    context.capacity = MAX_MANIFEST_BYTES;
    if (!performDownload(
            MANIFEST_URL,
            context,
            "Update server did not return a manifest",
            error,
            errorSize
        )) {
        return false;
    }
    if (context.received == 0 || context.received > MAX_MANIFEST_BYTES) {
        setError(error, errorSize, "Update manifest is invalid");
        return false;
    }
    json[context.received] = '\0';
    if (!validateManifest(json, manifest, error, errorSize)) return false;
    return true;
}

bool SourceTxUpdateTransport_install(
    const SourceTxUpdateManifest &manifest,
    SourceTxUpdateStatusFn status,
    SourceTxUpdateProgressFn progress,
    char *error,
    size_t errorSize
) {
    if (manifest.firmwareSize == 0 ||
        manifest.firmwareSize > MAX_FIRMWARE_BYTES) {
        setError(error, errorSize, "Firmware size is invalid");
        return false;
    }
    if (status != nullptr) status("Downloading release signature");
    uint8_t signature[MAX_SIGNATURE_BYTES];
    DownloadContext signatureDownload;
    signatureDownload.buffer = signature;
    signatureDownload.capacity = sizeof(signature);
    if (!performDownload(
            manifest.signatureUrl,
            signatureDownload,
            "Release signature is invalid",
            error,
            errorSize
        )) {
        return false;
    }
    if (signatureDownload.received == 0) {
        setError(error, errorSize, "Release signature is invalid");
        return false;
    }
    if (!Update.begin(manifest.firmwareSize, U_FLASH)) {
        setError(error, errorSize, "Inactive firmware slot is unavailable");
        return false;
    }

    if (status != nullptr) status("Downloading signed firmware");
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);
    DownloadContext firmwareDownload;
    firmwareDownload.target = DownloadTarget::FIRMWARE;
    firmwareDownload.expected = manifest.firmwareSize;
    firmwareDownload.sha = &sha;
    firmwareDownload.progress = progress;
    const bool downloaded = performDownload(
        manifest.firmwareUrl,
        firmwareDownload,
        "Firmware download was interrupted",
        error,
        errorSize
    );

    uint8_t digest[32];
    mbedtls_sha256_finish(&sha, digest);
    mbedtls_sha256_free(&sha);
    if (!downloaded || firmwareDownload.received != manifest.firmwareSize) {
        Update.abort();
        if (downloaded) {
            setError(error, errorSize, "Firmware size does not match release");
        }
        return false;
    }
    if (status != nullptr) status("Verifying firmware signature");
    char digestHex[65];
    digestToHex(digest, digestHex);
    if (strcmp(digestHex, manifest.sha256) != 0) {
        Update.abort();
        setError(error, errorSize, "Firmware checksum was rejected");
        return false;
    }
    if (!verifySignature(
            digest,
            signature,
            signatureDownload.received
        )) {
        Update.abort();
        setError(error, errorSize, "Firmware signature was rejected");
        return false;
    }
    if (!Update.end(false) || !Update.isFinished()) {
        setError(error, errorSize, "Firmware image validation failed");
        return false;
    }
    return true;
}

#endif
