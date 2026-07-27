#include "BatterySafety.h"

#include <Arduino.h>

#include "BatteryMonitor.h"
#include "Config.h"
#include "ModelManager.h"

namespace {

TransmitterSettings settings;
BatterySafetySnapshot state;
BatteryAlarmLevel candidateLevel = BATTERY_ALARM_NORMAL;
BatteryAlarmLevel dismissedLevel = BATTERY_ALARM_NORMAL;
uint32_t candidateSinceMs = 0;
uint32_t lastSampleMs = 0;

uint8_t resolveCells(BatteryType type, float voltage) {
    if (type == BATTERY_TYPE_1S) return 1;
    if (type == BATTERY_TYPE_2S) return 2;
    if (type == BATTERY_TYPE_3S) return 3;
    // Auto is intentionally conservative. A depleted 3S pack can overlap a
    // healthy 2S pack, which is why explicit 3S selection is recommended.
    if (voltage > 8.60f) return 3;
    if (voltage > 5.00f) return 2;
    return 1;
}

uint8_t estimatePercent(uint16_t mvPerCell) {
    if (mvPerCell >= 4200) return 100;
    if (mvPerCell <= 3300) return 0;
    return (uint8_t)((mvPerCell - 3300UL) * 100UL / 900UL);
}

BatteryAlarmLevel measuredLevel(
    bool sensorOk,
    uint16_t mvPerCell
) {
    if (!sensorOk) return BATTERY_ALARM_SENSOR_MISSING;
    const uint16_t low = settings.batteryLowMvPerCell;
    const uint16_t critical = settings.batteryCriticalMvPerCell;

    if (state.level == BATTERY_ALARM_CRITICAL) {
        if (mvPerCell <= critical + BATTERY_ALARM_HYSTERESIS_MV) {
            return BATTERY_ALARM_CRITICAL;
        }
    }
    if (state.level == BATTERY_ALARM_LOW) {
        if (mvPerCell <= low + BATTERY_ALARM_HYSTERESIS_MV) {
            return mvPerCell <= critical
                ? BATTERY_ALARM_CRITICAL
                : BATTERY_ALARM_LOW;
        }
    }
    if (mvPerCell <= critical) return BATTERY_ALARM_CRITICAL;
    if (mvPerCell <= low) return BATTERY_ALARM_LOW;
    return BATTERY_ALARM_NORMAL;
}

}  // namespace

const char *BatterySafety_typeName(BatteryType type) {
    if (type == BATTERY_TYPE_1S) return "1S LIPO";
    if (type == BATTERY_TYPE_2S) return "2S LIPO";
    if (type == BATTERY_TYPE_3S) return "3S LIPO";
    return "AUTO";
}

void BatterySafety_begin() {
    if (!ModelManager_loadTransmitterSettings(settings)) {
        settings = ModelManager_createDefaultTransmitterSettings();
    }
    state = BatterySafetySnapshot();
    candidateLevel = BATTERY_ALARM_NORMAL;
    dismissedLevel = BATTERY_ALARM_NORMAL;
    candidateSinceMs = 0;
    lastSampleMs = 0;
    BatterySafety_configure(settings);
    BatterySafety_update();
}

void BatterySafety_configure(const TransmitterSettings &newSettings) {
    const bool wasEnabled = state.warningsEnabled;
    settings = newSettings;
    state.configuredType = settings.batteryType;
    state.warningsEnabled = settings.batteryWarningsEnabled;
    if (!state.warningsEnabled) {
        state.alertVisible = false;
    } else if (!wasEnabled && state.level != BATTERY_ALARM_NORMAL) {
        dismissedLevel = BATTERY_ALARM_NORMAL;
        state.alertVisible = true;
    }
    candidateSinceMs = millis();
}

void BatterySafety_update() {
    const uint32_t now = millis();
    if (lastSampleMs != 0 && now - lastSampleMs < BATTERY_REFRESH_MS) return;
    lastSampleMs = now;

    const BatterySnapshot battery = BatteryMonitor_read();
    state.sensorOk = battery.sensorOk;
    state.voltage = battery.voltage;
    state.configuredType = settings.batteryType;
    state.warningsEnabled = settings.batteryWarningsEnabled;
    state.resolvedCellCount = battery.sensorOk
        ? resolveCells(settings.batteryType, battery.voltage)
        : 0;
    state.millivoltsPerCell = state.resolvedCellCount > 0
        ? (uint16_t)(battery.voltage * 1000.0f / state.resolvedCellCount)
        : 0;
    state.percent = state.resolvedCellCount > 0
        ? estimatePercent(state.millivoltsPerCell)
        : 0;

    const BatteryAlarmLevel measured = measuredLevel(
        battery.sensorOk,
        state.millivoltsPerCell
    );
    if (measured != candidateLevel) {
        candidateLevel = measured;
        candidateSinceMs = now;
    }

    if (
        measured != state.level &&
        now - candidateSinceMs >= BATTERY_ALARM_CONFIRM_MS
    ) {
        const BatteryAlarmLevel previousLevel = state.level;
        state.level = measured;
        if (state.level == BATTERY_ALARM_NORMAL) {
            dismissedLevel = BATTERY_ALARM_NORMAL;
            state.alertVisible = false;
        } else if (state.warningsEnabled) {
            const bool escalated =
                state.level == BATTERY_ALARM_CRITICAL &&
                previousLevel == BATTERY_ALARM_LOW;
            const bool changedCategory =
                previousLevel == BATTERY_ALARM_SENSOR_MISSING ||
                state.level == BATTERY_ALARM_SENSOR_MISSING;
            if (
                dismissedLevel == BATTERY_ALARM_NORMAL ||
                escalated ||
                changedCategory
            ) {
                state.alertVisible = true;
            }
        }
    }

    if (!state.warningsEnabled) state.alertVisible = false;
}

void BatterySafety_dismissAlert() {
    dismissedLevel = state.level;
    state.alertVisible = false;
}

BatterySafetySnapshot BatterySafety_snapshot() {
    return state;
}

TransmitterSettings BatterySafety_settings() {
    return settings;
}
