#include "RecoverySettings.h"

#include <Preferences.h>
#include <string.h>

#include "BatteryMonitor.h"
#include "ModelManager.h"
#include "SourceTxStorage.h"

namespace {

constexpr uint32_t STORAGE_MAGIC = 0x52435458UL;

template <typename Payload>
struct StorageBlob {
    uint32_t magic;
    uint8_t version;
    Payload payload;
    uint32_t checksum;
};

TransmitterSettings settings;
UiAccentColor accent = UI_ACCENT_BLUE;

uint32_t checksum(const void *value, size_t size) {
    const uint8_t *bytes = static_cast<const uint8_t *>(value);
    uint32_t sum = 0;
    for (size_t index = 0; index < size; index++) {
        sum = sum * 31U + bytes[index];
    }
    return sum;
}

void load() {
    settings = TransmitterSettings();
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(preferences, "rctx", true)) {
        return;
    }
    StorageBlob<TransmitterSettings> record = {};
    if (preferences.isKey("txSettings") &&
        preferences.getBytesLength("txSettings") == sizeof(record) &&
        preferences.getBytes("txSettings", &record, sizeof(record)) ==
            sizeof(record) &&
        record.magic == STORAGE_MAGIC &&
        record.version == TRANSMITTER_SETTINGS_STORAGE_VERSION &&
        record.checksum == checksum(&record.payload, sizeof(record.payload))) {
        settings = record.payload;
    }
    uint8_t savedAccent = preferences.getUChar("uiAccent", UI_ACCENT_BLUE);
    preferences.end();
    accent = savedAccent < UI_ACCENT_COUNT
        ? static_cast<UiAccentColor>(savedAccent)
        : UI_ACCENT_BLUE;
    if (settings.themeMode != UI_THEME_DARK &&
        settings.themeMode != UI_THEME_LIGHT) {
        settings.themeMode = UI_THEME_DARK;
    }
    if (settings.displayBrightnessPercent < 20 ||
        settings.displayBrightnessPercent > 100) {
        settings.displayBrightnessPercent =
            SourceTxDefaults::DISPLAY_BRIGHTNESS_PERCENT;
    }
    if (settings.batteryType < BATTERY_TYPE_1S ||
        settings.batteryType > BATTERY_TYPE_AUTO) {
        settings.batteryType = BATTERY_TYPE_AUTO;
    }
    if (settings.batteryLowMvPerCell <
            SourceTxDefaults::BATTERY_LOW_MIN_MV_PER_CELL ||
        settings.batteryLowMvPerCell >
            SourceTxDefaults::BATTERY_LOW_MAX_MV_PER_CELL ||
        settings.batteryCriticalMvPerCell <
            SourceTxDefaults::BATTERY_CRITICAL_MIN_MV_PER_CELL ||
        settings.batteryCriticalMvPerCell >
            SourceTxDefaults::BATTERY_CRITICAL_MAX_MV_PER_CELL ||
        settings.batteryCriticalMvPerCell >= settings.batteryLowMvPerCell) {
        settings.batteryLowMvPerCell =
            SourceTxDefaults::TX_BATTERY_LOW_MV_PER_CELL;
        settings.batteryCriticalMvPerCell =
            SourceTxDefaults::TX_BATTERY_CRITICAL_MV_PER_CELL;
    }
}

uint8_t cellCount(float voltage) {
    if (settings.batteryType == BATTERY_TYPE_1S) return 1;
    if (settings.batteryType == BATTERY_TYPE_2S) return 2;
    if (settings.batteryType == BATTERY_TYPE_3S) return 3;
    return voltage > 8.70f ? 3 : 0;
}

uint8_t batteryPercent(uint16_t millivoltsPerCell) {
    if (millivoltsPerCell >= SourceTxDefaults::TX_BATTERY_FULL_MV_PER_CELL) {
        return 100;
    }
    if (millivoltsPerCell <= SourceTxDefaults::BATTERY_EMPTY_MV_PER_CELL) {
        return 0;
    }
    return static_cast<uint8_t>(
        (millivoltsPerCell - SourceTxDefaults::BATTERY_EMPTY_MV_PER_CELL) *
        100UL /
        (SourceTxDefaults::TX_BATTERY_FULL_MV_PER_CELL -
         SourceTxDefaults::BATTERY_EMPTY_MV_PER_CELL)
    );
}

}  // namespace

void RecoverySettings_begin() {
    load();
    BatteryMonitor_begin();
}

UiThemeMode RecoverySettings_theme() { return settings.themeMode; }
UiAccentColor RecoverySettings_accent() { return accent; }
uint8_t RecoverySettings_brightnessPercent() {
    return settings.displayBrightnessPercent;
}

RecoveryBatterySnapshot RecoverySettings_battery() {
    const BatterySnapshot measurement = BatteryMonitor_read();
    RecoveryBatterySnapshot result;
    result.sensorOk = measurement.sensorOk;
    result.voltage = measurement.voltage;
    if (!measurement.sensorOk || measurement.voltage < 2.50f) return result;
    const uint8_t cells = cellCount(measurement.voltage);
    if (cells == 0) {
        result.installBlocked = true;
        return result;
    }
    const uint16_t perCell = static_cast<uint16_t>(
        measurement.voltage * 1000.0f / cells
    );
    result.percent = batteryPercent(perCell);
    result.installBlocked =
        perCell <= settings.batteryCriticalMvPerCell || result.percent < 15;
    return result;
}
