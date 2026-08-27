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
uint8_t latchedAutoCellCount = 0;

constexpr float BATTERY_ATTACHED_MIN_V = 2.50f;
constexpr float AUTO_CELL_MIN_PLAUSIBLE_V = 3.00f;
constexpr float AUTO_CELL_MAX_PLAUSIBLE_V = 4.35f;

uint8_t identifyCellCount(float packVoltage) {
    uint8_t match = 0;
    for (uint8_t cells = 1; cells <= 3; cells++) {
        const float perCell = packVoltage / cells;
        if (perCell < AUTO_CELL_MIN_PLAUSIBLE_V ||
            perCell > AUTO_CELL_MAX_PLAUSIBLE_V) continue;
        if (match != 0) return 0;
        match = cells;
    }
    return match;
}

uint8_t configuredCells(BatteryType type) {
    if (type == BATTERY_TYPE_1S) return 1;
    if (type == BATTERY_TYPE_2S) return 2;
    if (type == BATTERY_TYPE_3S) return 3;
    return 0;
}

uint8_t estimatePercent(uint16_t mvPerCell) {
    // Display 4.15 V/cell as full; alarms still use measured voltage.
    if (mvPerCell >= SourceTxDefaults::TX_BATTERY_FULL_MV_PER_CELL) {
        return 100;
    }
    if (mvPerCell <= SourceTxDefaults::BATTERY_EMPTY_MV_PER_CELL) return 0;
    return (uint8_t)(
        (mvPerCell - SourceTxDefaults::BATTERY_EMPTY_MV_PER_CELL) * 100UL /
        (SourceTxDefaults::TX_BATTERY_FULL_MV_PER_CELL -
         SourceTxDefaults::BATTERY_EMPTY_MV_PER_CELL)
    );
}

BatteryAlarmLevel measuredLevel(
    bool sensorOk,
    bool measurementUsable,
    uint16_t mvPerCell
) {
    if (!sensorOk) return BATTERY_ALARM_SENSOR_MISSING;
    if (!measurementUsable) return BATTERY_ALARM_NORMAL;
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
    latchedAutoCellCount = 0;
    BatterySafety_configure(settings);
    BatterySafety_update();
}

void BatterySafety_configure(const TransmitterSettings &newSettings) {
    const bool wasEnabled = state.warningsEnabled;
    const BatteryType previousType = settings.batteryType;
    settings = newSettings;
    if (settings.batteryType != BATTERY_TYPE_AUTO ||
        previousType != settings.batteryType) {
        latchedAutoCellCount = 0;
    }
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
    state.identification = battery.sensorOk
        ? BATTERY_IDENTIFICATION_USB_ONLY
        : BATTERY_IDENTIFICATION_UNAVAILABLE;
    state.requiresCellSelection = false;
    uint8_t resolvedCells = 0;
    if (battery.sensorOk && battery.voltage >= BATTERY_ATTACHED_MIN_V) {
        resolvedCells = configuredCells(settings.batteryType);
        if (settings.batteryType == BATTERY_TYPE_AUTO) {
            if (latchedAutoCellCount == 0) {
                latchedAutoCellCount = identifyCellCount(battery.voltage);
            }
            resolvedCells = latchedAutoCellCount;
            state.requiresCellSelection = resolvedCells == 0;
            state.identification = state.requiresCellSelection
                ? BATTERY_IDENTIFICATION_AMBIGUOUS
                : BATTERY_IDENTIFICATION_RESOLVED;
        } else {
            state.identification = BATTERY_IDENTIFICATION_RESOLVED;
        }
    }
    state.resolvedCellCount = resolvedCells;
    state.millivoltsPerCell = state.resolvedCellCount > 0
        ? (uint16_t)(battery.voltage * 1000.0f / state.resolvedCellCount)
        : 0;
    state.percent = state.resolvedCellCount > 0
        ? estimatePercent(state.millivoltsPerCell)
        : 0;

    const BatteryAlarmLevel measured = measuredLevel(
        battery.sensorOk,
        resolvedCells > 0,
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
