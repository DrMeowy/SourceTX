#include "BootDiagnostics.h"

#include <Preferences.h>
#include <esp_system.h>
#include <stddef.h>

#include "Debug.h"

namespace {

constexpr char NVS_NAMESPACE[] = "stx_health";
constexpr char NVS_KEY[] = "boot";
constexpr uint32_t HEALTH_MAGIC = 0x53545848UL;  // STXH
constexpr uint8_t HEALTH_VERSION = 1;

struct PersistedHealth {
    uint32_t magic = HEALTH_MAGIC;
    uint8_t version = HEALTH_VERSION;
    uint8_t lastResetReason = 0;
    uint16_t reserved = 0;
    uint32_t bootCount = 0;
    uint32_t abnormalResetCount = 0;
    uint32_t panicResetCount = 0;
    uint32_t watchdogResetCount = 0;
    uint32_t brownoutResetCount = 0;
    uint32_t checksum = 0;
};

BootDiagnosticsSnapshot state;

uint32_t checksum(const PersistedHealth &health) {
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&health);
    uint32_t value = 2166136261UL;
    for (size_t index = 0; index < offsetof(PersistedHealth, checksum); index++) {
        value ^= bytes[index];
        value *= 16777619UL;
    }
    return value;
}

bool valid(const PersistedHealth &health) {
    return health.magic == HEALTH_MAGIC &&
        health.version == HEALTH_VERSION &&
        health.checksum == checksum(health);
}

const char *reasonName(esp_reset_reason_t reason) {
    switch (reason) {
        case ESP_RST_POWERON:  return "POWER ON";
        case ESP_RST_EXT:      return "EXTERNAL";
        case ESP_RST_SW:       return "SOFTWARE";
        case ESP_RST_PANIC:    return "PANIC";
        case ESP_RST_INT_WDT:  return "INT WDT";
        case ESP_RST_TASK_WDT: return "TASK WDT";
        case ESP_RST_WDT:      return "WDT";
        case ESP_RST_DEEPSLEEP:return "DEEP SLEEP";
        case ESP_RST_BROWNOUT: return "BROWNOUT";
        case ESP_RST_SDIO:     return "SDIO";
        case ESP_RST_UNKNOWN:
        default:               return "UNKNOWN";
    }
}

bool isWatchdog(esp_reset_reason_t reason) {
    return reason == ESP_RST_INT_WDT || reason == ESP_RST_TASK_WDT ||
        reason == ESP_RST_WDT;
}

bool isAbnormal(esp_reset_reason_t reason) {
    return reason == ESP_RST_PANIC || isWatchdog(reason) ||
        reason == ESP_RST_BROWNOUT;
}

}  // namespace

void BootDiagnostics_begin() {
    const esp_reset_reason_t reason = esp_reset_reason();
    PersistedHealth health;
    Preferences preferences;
    const bool opened = preferences.begin(NVS_NAMESPACE, false);
    if (opened && preferences.getBytesLength(NVS_KEY) == sizeof(health)) {
        PersistedHealth stored;
        if (preferences.getBytes(NVS_KEY, &stored, sizeof(stored)) ==
                sizeof(stored) && valid(stored)) {
            health = stored;
        }
    }

    health.lastResetReason = (uint8_t)reason;
    health.bootCount++;
    if (isAbnormal(reason)) health.abnormalResetCount++;
    if (reason == ESP_RST_PANIC) health.panicResetCount++;
    if (isWatchdog(reason)) health.watchdogResetCount++;
    if (reason == ESP_RST_BROWNOUT) health.brownoutResetCount++;
    health.checksum = checksum(health);

    if (opened) {
        if (preferences.putBytes(NVS_KEY, &health, sizeof(health)) !=
            sizeof(health)) {
            DEBUG_PRINTLN("[SYSTEM] Boot health save failed");
        }
        preferences.end();
    }

    state.resetReason = reasonName(reason);
    state.bootCount = health.bootCount;
    state.abnormalResetCount = health.abnormalResetCount;
    state.panicResetCount = health.panicResetCount;
    state.watchdogResetCount = health.watchdogResetCount;
    state.brownoutResetCount = health.brownoutResetCount;
    DEBUG_PRINTF(
        "[SYSTEM] Reset: %s, boots %lu, abnormal %lu\n",
        state.resetReason,
        (unsigned long)state.bootCount,
        (unsigned long)state.abnormalResetCount
    );
}

BootDiagnosticsSnapshot BootDiagnostics_snapshot() {
    return state;
}

bool BootDiagnostics_clear() {
    Preferences preferences;
    if (!preferences.begin(NVS_NAMESPACE, false)) return false;
    const bool cleared = preferences.remove(NVS_KEY) ||
        !preferences.isKey(NVS_KEY);
    preferences.end();
    if (!cleared) return false;

    // Keep the current reset reason useful while clearing accumulated history.
    state.bootCount = 0;
    state.abnormalResetCount = 0;
    state.panicResetCount = 0;
    state.watchdogResetCount = 0;
    state.brownoutResetCount = 0;
    return true;
}
