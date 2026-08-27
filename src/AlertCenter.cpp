#include "AlertCenter.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "BatterySafety.h"
#include "ControlRouter.h"
#include "Config.h"
#include "ModelManager.h"
#include "SharedState.h"
#include "StartupPreflight.h"
#include "RuntimeSupervisor.h"
#include "RxBatteryCalibration.h"
#include "ModelTimer.h"
#include "InactivityMonitor.h"
#include "FeedbackController.h"
#include "RuntimeSafety.h"
#include "VoiceAudioController.h"
#include "FirmwareUpdateManager.h"
#include "TelemetryAlarmPolicy.h"
#include "TelemetryUnits.h"
#include "SourceTxStorage.h"

namespace {

constexpr uint8_t MAX_ALERTS = ALERT_ID_COUNT;

struct AlertEntry {
    AlertId id;
    AlertSeverity severity;
    uint8_t priority;
    char title[28];
    char message[88];
};

AlertEntry queue[MAX_ALERTS];
uint8_t queueCount = 0;
AlertHistoryEntry history[ALERT_HISTORY_CAPACITY];
uint8_t historyCount = 0;
uint32_t activeMask = 0;
uint32_t acknowledgedMask = 0;
uint32_t lastUpdateMs = 0;
bool telemetryWasOnline = false;
bool moduleWasConnected = false;
// Prefer receiver-disconnected over the generic telemetry alarm.
bool explicitDisconnectActive = false;
uint32_t moduleDisconnectedSinceMs = 0;
uint32_t telemetryLostSinceMs = 0;
uint32_t lowLinkSinceMs = 0;
uint32_t modelInvalidSinceMs = 0;
uint32_t throttleUnsafeSinceMs = 0;
enum RxBatteryAlarmState : uint8_t {
    RX_ALARM_NORMAL = 0,
    RX_ALARM_LOW,
    RX_ALARM_CRITICAL
};
RxBatteryAlarmState rxBatteryLevel = RX_ALARM_NORMAL;
RxBatteryAlarmState rxBatteryCandidate = RX_ALARM_NORMAL;
uint32_t rxBatteryCandidateSinceMs = 0;

uint32_t bitFor(AlertId id) {
    return 1UL << (uint8_t)id;
}

int findAlert(AlertId id) {
    for (uint8_t i = 0; i < queueCount; i++) {
        if (queue[i].id == id) return i;
    }
    return -1;
}

void removeAt(uint8_t index) {
    if (index >= queueCount) return;
    for (uint8_t i = index; i + 1 < queueCount; i++) {
        queue[i] = queue[i + 1];
    }
    queueCount--;
}

void recordActivated(
    AlertId id,
    AlertSeverity severity,
    const char *title
) {
    const uint8_t moveCount = historyCount < ALERT_HISTORY_CAPACITY
        ? historyCount
        : ALERT_HISTORY_CAPACITY - 1;
    for (uint8_t i = moveCount; i > 0; i--) history[i] = history[i - 1];
    AlertHistoryEntry &entry = history[0];
    entry = AlertHistoryEntry();
    entry.id = id;
    entry.severity = severity;
    entry.timestampSeconds = millis() / 1000UL;
    entry.active = true;
    snprintf(entry.title, sizeof(entry.title), "%s", title);
    if (historyCount < ALERT_HISTORY_CAPACITY) historyCount++;
}

void markHistoryResolved(AlertId id) {
    for (uint8_t i = 0; i < historyCount; i++) {
        if (history[i].id == id && history[i].active) {
            history[i].active = false;
            return;
        }
    }
}

void markHistoryAcknowledged(AlertId id) {
    for (uint8_t i = 0; i < historyCount; i++) {
        if (history[i].id == id && history[i].active) {
            history[i].acknowledged = true;
            return;
        }
    }
}

void enqueue(
    AlertId id,
    AlertSeverity severity,
    uint8_t priority,
    const char *title,
    const char *message
) {
    if (findAlert(id) >= 0 || queueCount >= MAX_ALERTS) return;
    AlertEntry entry;
    entry.id = id;
    entry.severity = severity;
    entry.priority = priority;
    snprintf(entry.title, sizeof(entry.title), "%s", title);
    snprintf(entry.message, sizeof(entry.message), "%s", message);

    uint8_t insertAt = queueCount;
    while (insertAt > 0 && queue[insertAt - 1].priority < priority) {
        queue[insertAt] = queue[insertAt - 1];
        insertAt--;
    }
    queue[insertAt] = entry;
    queueCount++;
}

void setCondition(
    AlertId id,
    bool active,
    AlertSeverity severity,
    uint8_t priority,
    const char *title,
    const char *message
) {
    const uint32_t bit = bitFor(id);
    if (!active) {
        if ((activeMask & bit) != 0) markHistoryResolved(id);
        activeMask &= ~bit;
        acknowledgedMask &= ~bit;
        const int index = findAlert(id);
        if (index >= 0) removeAt((uint8_t)index);
        return;
    }

    const bool newlyActive = (activeMask & bit) == 0;
    activeMask |= bit;
    if (newlyActive) {
        acknowledgedMask &= ~bit;
        recordActivated(id, severity, title);
        FeedbackController_request(
            severity == ALERT_SEVERITY_CRITICAL
                ? FEEDBACK_EVENT_CRITICAL
                : FEEDBACK_EVENT_WARNING
        );
        VoiceAudioController_requestAlert(id, severity);
    }
    if ((acknowledgedMask & bit) == 0) {
        enqueue(id, severity, priority, title, message);
    }
}

}  // namespace

void AlertCenter_begin() {
    queueCount = 0;
    historyCount = 0;
    activeMask = 0;
    acknowledgedMask = 0;
    lastUpdateMs = 0;
    telemetryWasOnline = false;
    moduleWasConnected = false;
    explicitDisconnectActive = false;
    moduleDisconnectedSinceMs = 0;
    telemetryLostSinceMs = 0;
    lowLinkSinceMs = 0;
    modelInvalidSinceMs = 0;
    throttleUnsafeSinceMs = 0;
    rxBatteryLevel = RX_ALARM_NORMAL;
    rxBatteryCandidate = RX_ALARM_NORMAL;
    rxBatteryCandidateSinceMs = 0;
    AlertCenter_update();
}

void AlertCenter_update() {
    const uint32_t now = millis();
    if (lastUpdateMs != 0 && now - lastUpdateMs < 100) return;
    lastUpdateMs = now;

    ModelConfig model;
    RadioControlSettings inputMap;
    uint8_t modelIndex = 1;
    const bool modelAvailable =
        SharedState_getActiveModel(model, modelIndex, 0);
    const bool inputMapAvailable =
        SharedState_getRadioControlSettings(inputMap, 0);
    if (modelAvailable && inputMapAvailable) {
        const ControlRouteValidation validation =
            ControlRouter_validateModel(model, inputMap);
        const bool calibrationInvalid =
            (validation.issues & CONTROL_ROUTE_CALIBRATION_INVALID) != 0;
        const bool modelInvalid =
            (validation.issues & CONTROL_ROUTE_ENDPOINTS_INVALID) != 0 ||
            (validation.issues & CONTROL_ROUTE_SOURCE_INVALID) != 0;

        if (modelInvalid) {
            if (modelInvalidSinceMs == 0) modelInvalidSinceMs = now;
        } else {
            modelInvalidSinceMs = 0;
        }

        setCondition(
            ALERT_CALIBRATION_INVALID,
            calibrationInvalid,
            ALERT_SEVERITY_CRITICAL,
            100,
            "CALIBRATION INVALID",
            "OUTPUT REMAINS LOCKED\nOPEN RADIO > CONTROLS & CHANNELS"
        );
        setCondition(
            ALERT_MODEL_INVALID,
            modelInvalidSinceMs != 0 && now - modelInvalidSinceMs >= 500,
            ALERT_SEVERITY_CRITICAL,
            95,
            "CHANNEL CONFIG ERROR",
            "CHECK CONTROLS, CHANNELS\nAND ENDPOINTS"
        );
    }

    const StartupPreflightSnapshot preflight = StartupPreflight_snapshot();
    const bool throttleUnsafeCandidate =
        StartupPreflight_hasActionableThrottleFault(preflight) &&
        !RuntimeSafety_snapshot().configurationInhibit;
    if (throttleUnsafeCandidate) {
        if (throttleUnsafeSinceMs == 0) throttleUnsafeSinceMs = now;
    } else {
        throttleUnsafeSinceMs = 0;
    }
    setCondition(
        ALERT_THROTTLE_UNSAFE,
        throttleUnsafeSinceMs != 0 && now - throttleUnsafeSinceMs >= 400,
        ALERT_SEVERITY_CRITICAL,
        85,
        preflight.throttleControlCentered
            ? "THROTTLE NEUTRAL INVALID"
            : "CENTER THROTTLE",
        preflight.throttleControlCentered
            ? "OUTPUT TRIM IS OUTSIDE SAFE CENTER\nSET ESC NEUTRAL WITH MIDPOINT"
            : "THROTTLE OUTPUT IS LOCKED\nCENTER CONTROL TO CONTINUE"
    );
    setCondition(
        ALERT_THROTTLE_HOLD_STARTUP,
        !preflight.accepted && preflight.throttleHoldSwitchActive,
        ALERT_SEVERITY_CRITICAL,
        106,
        "THROTTLE HOLD ACTIVE",
        "DISABLE HOLD SWITCH\nSTEERING AND THROTTLE LOCKED"
    );
    setCondition(
        ALERT_ARM_SWITCH_STARTUP,
        !preflight.accepted && preflight.armSwitchActive,
        ALERT_SEVERITY_CRITICAL,
        107,
        "ARM SWITCH ACTIVE",
        "DISARM BEFORE USE\nSTEERING AND THROTTLE LOCKED"
    );
    setCondition(
        ALERT_STORAGE_RECOVERED,
        !ModelManager_isActiveModelStorageHealthy(),
        ALERT_SEVERITY_CRITICAL,
        105,
        SourceTxStorage_recoveryRequired()
            ? "STORAGE RECOVERY REQUIRED"
            : "STORAGE OUTPUT LOCKED",
        SourceTxStorage_recoveryRequired()
            ? "MODEL DATA WAS PRESERVED\nUSE USB SERVICE / FACTORY RECOVERY"
            : "ACTIVE CONFIGURATION COULD NOT BE VERIFIED\nOUTPUT REMAINS INHIBITED"
    );

    const BatterySafetySnapshot battery = BatterySafety_snapshot();
    const bool warnings = battery.warningsEnabled;
    setCondition(
        ALERT_BATTERY_CRITICAL,
        warnings && battery.level == BATTERY_ALARM_CRITICAL,
        ALERT_SEVERITY_CRITICAL,
        90,
        "BATTERY CRITICAL",
        "STOP OPERATION AND CHARGE\nOR REPLACE THE TX BATTERY"
    );
    setCondition(
        ALERT_BATTERY_LOW,
        warnings && battery.level == BATTERY_ALARM_LOW,
        ALERT_SEVERITY_WARNING,
        60,
        "BATTERY LOW",
        "TRANSMITTER BATTERY IS LOW\nPLAN TO STOP SOON"
    );
    setCondition(
        ALERT_BATTERY_SENSOR,
        warnings && battery.level == BATTERY_ALARM_SENSOR_MISSING,
        ALERT_SEVERITY_WARNING,
        50,
        "BATTERY SENSOR",
        "INA219 NOT FOUND\nVOLTAGE ALARMS UNAVAILABLE"
    );
    setCondition(
        ALERT_BATTERY_CONFIGURATION,
        warnings && battery.requiresCellSelection,
        ALERT_SEVERITY_WARNING,
        52,
        "SELECT BATTERY TYPE",
        "AUTO CELL COUNT IS AMBIGUOUS\nSELECT 1S / 2S / 3S FOR ACCURATE ALARMS"
    );

    const RuntimeSupervisorSnapshot supervisor = RuntimeSupervisor_snapshot();
    setCondition(
        ALERT_CONTROL_PIPELINE,
        supervisor.channelPipelineFault,
        ALERT_SEVERITY_CRITICAL,
        110,
        "CONTROL PIPELINE",
        "CHANNEL UPDATES STOPPED\nTHROTTLE OUTPUT IS LOCKED"
    );
    setCondition(
        ALERT_CONTROL_TIMING,
        supervisor.channelTimingWarning,
        ALERT_SEVERITY_WARNING,
        80,
        "CONTROL TIMING",
        "CHANNEL DEADLINES MISSED\nCHECK SYSTEM DIAGNOSTICS"
    );
    setCondition(
        ALERT_LOW_MEMORY,
        supervisor.lowMemoryWarning,
        ALERT_SEVERITY_WARNING,
        75,
        "SYSTEM MEMORY LOW",
        "CLOSE ACTIVE TOOLS\nRESTART IF WARNING PERSISTS"
    );

    const ModelTimerSnapshot timer1 = ModelTimer_snapshot(0);
    const ModelTimerSnapshot timer2 = ModelTimer_snapshot(1);
    const TransmitterSettings transmitterSettings = BatterySafety_settings();
    const uint8_t linkWarningPercent =
        TelemetryAlarmPolicy::sanitizeWarningPercent(
            transmitterSettings.telemetryLqWarningPercent);
    TelemetryState telemetry;
    const bool telemetryAvailable = SharedState_getTelemetry(telemetry, 0);
    const bool moduleStatusFresh = telemetryAvailable &&
        telemetry.moduleStatusSeen &&
        telemetry.moduleStatusUpdateMs > 0 &&
        now - telemetry.moduleStatusUpdateMs <
            CRSF_MODULE_STATUS_TIMEOUT_MS;
    const bool receiverLinkSeen = telemetryWasOnline ||
        (telemetryAvailable && telemetry.online);
    if (
        moduleStatusFresh && receiverLinkSeen &&
        (telemetry.moduleStatus == CRSF_MODULE_STATUS_CONNECTED ||
         telemetry.moduleStatus == CRSF_MODULE_STATUS_MODEL_MISMATCH ||
         telemetry.moduleStatus == CRSF_MODULE_STATUS_ARMED)
    ) {
        moduleWasConnected = true;
    }
    if (moduleStatusFresh &&
        telemetry.moduleStatus != CRSF_MODULE_STATUS_DISCONNECTED &&
        telemetry.moduleStatus != CRSF_MODULE_STATUS_UNKNOWN) {
        explicitDisconnectActive = false;
    }
    const bool explicitModelMismatch = moduleStatusFresh &&
        telemetry.moduleStatus == CRSF_MODULE_STATUS_MODEL_MISMATCH;
    const bool disconnectedCandidate = moduleStatusFresh &&
        moduleWasConnected &&
        telemetry.moduleStatus == CRSF_MODULE_STATUS_DISCONNECTED;
    if (disconnectedCandidate) {
        if (moduleDisconnectedSinceMs == 0) {
            moduleDisconnectedSinceMs = now;
        }
    } else {
        moduleDisconnectedSinceMs = 0;
    }
    const bool explicitReceiverDisconnected = disconnectedCandidate &&
        moduleDisconnectedSinceMs != 0 &&
        now - moduleDisconnectedSinceMs >=
            CRSF_MODULE_STATUS_DISCONNECT_CONFIRM_MS;
    if (explicitReceiverDisconnected) explicitDisconnectActive = true;
    if (telemetryAvailable && telemetry.online) {
        explicitDisconnectActive = false;
    }
    if (telemetryAvailable && telemetry.online) {
        telemetryWasOnline = true;
        telemetryLostSinceMs = 0;
    } else if (telemetryWasOnline && telemetryLostSinceMs == 0) {
        telemetryLostSinceMs = now;
    }
    if (
        telemetryAvailable && telemetry.online &&
        TelemetryAlarmPolicy::linkIsLow(
            telemetry.lq,
            linkWarningPercent)
    ) {
        if (lowLinkSinceMs == 0) lowLinkSinceMs = now;
    } else if (
        !telemetryAvailable ||
        !telemetry.online ||
        TelemetryAlarmPolicy::linkHasCleared(
            telemetry.lq,
            linkWarningPercent)
    ) {
        lowLinkSinceMs = 0;
    }
    setCondition(
        ALERT_TELEMETRY_LOST,
            transmitterSettings.telemetryAlarmsEnabled &&
            telemetryWasOnline &&
            !explicitModelMismatch &&
            !explicitDisconnectActive &&
            TelemetryAlarmPolicy::lossDelayElapsed(
                now,
                telemetryLostSinceMs,
                transmitterSettings.telemetryLossDelayMs),
        ALERT_SEVERITY_WARNING,
        72,
        "TELEMETRY LOST",
        "RECEIVER TELEMETRY STOPPED\nCONTROL LINK MAY BE DEGRADED"
    );
    setCondition(
        ALERT_RECEIVER_MODEL_MISMATCH,
        explicitModelMismatch,
        ALERT_SEVERITY_CRITICAL,
        104,
        "RECEIVER MODEL MISMATCH",
        "THE ELRS MODULE REJECTED THIS MODEL\nCHECK MODEL MATCH SETTINGS"
    );
    // A zero ELRS status means the receiver is absent or powered off.
    setCondition(
        ALERT_RECEIVER_DISCONNECTED,
        false,
        ALERT_SEVERITY_WARNING,
        74,
        "RECEIVER DISCONNECTED",
        "CHECK VEHICLE POWER, RANGE\nAND RECEIVER ANTENNA"
    );
    char lowLinkMessage[88];
    snprintf(
        lowLinkMessage,
        sizeof(lowLinkMessage),
        "LINK QUALITY BELOW %u%%\nREDUCE RANGE OR CHECK ANTENNAS",
        linkWarningPercent
    );
    setCondition(
        ALERT_LINK_QUALITY,
        transmitterSettings.telemetryAlarmsEnabled &&
            lowLinkSinceMs != 0 && now - lowLinkSinceMs >= 1500,
        ALERT_SEVERITY_WARNING,
        73,
        "LINK QUALITY LOW",
        lowLinkMessage
    );

    const TelemetryThresholdSettings &thresholds =
        transmitterSettings.telemetryThresholds;
    const bool sensorAlarms = transmitterSettings.telemetryAlarmsEnabled &&
        telemetryAvailable && telemetry.online;
    const bool temperatureFresh = telemetry.temperatureSeen &&
        now - telemetry.temperatureUpdateMs < 3000U;
    const bool rpmFresh = telemetry.rpmSeen &&
        now - telemetry.rpmUpdateMs < 3000U;
    const bool batteryFresh = telemetry.receiverBatteryValid &&
        now - telemetry.receiverBatteryUpdateMs < 3000U;
    const bool gpsFresh = telemetry.gpsSeen &&
        now - telemetry.gpsUpdateMs < 3000U;
    char thresholdMessage[88];
    char measuredTemperature[18];
    char limitTemperature[18];
    TelemetryUnits::formatTemperature(
        telemetry.temperatureDeciC,
        measuredTemperature,
        sizeof(measuredTemperature));
    TelemetryUnits::formatTemperature(
        thresholds.maximumTemperatureC * 10,
        limitTemperature,
        sizeof(limitTemperature));
    snprintf(thresholdMessage, sizeof(thresholdMessage),
        "TEMPERATURE %s EXCEEDS %s\nREDUCE LOAD AND COOL DOWN",
        measuredTemperature, limitTemperature);
    setCondition(
        ALERT_TELEMETRY_TEMPERATURE,
        sensorAlarms && thresholds.temperatureEnabled && temperatureFresh &&
            telemetry.temperatureDeciC >=
                thresholds.maximumTemperatureC * 10,
        ALERT_SEVERITY_WARNING, 76, "TEMPERATURE HIGH", thresholdMessage);
    snprintf(thresholdMessage, sizeof(thresholdMessage),
        "CURRENT %.1f A EXCEEDS %.1f A\nREDUCE LOAD",
        telemetry.receiverCurrentMa / 1000.0f,
        thresholds.maximumCurrentDeciA / 10.0f);
    setCondition(
        ALERT_TELEMETRY_CURRENT,
        sensorAlarms && thresholds.currentEnabled && batteryFresh &&
            telemetry.receiverCurrentMa >=
                (uint32_t)thresholds.maximumCurrentDeciA * 100U,
        ALERT_SEVERITY_WARNING, 75, "CURRENT HIGH", thresholdMessage);
    snprintf(thresholdMessage, sizeof(thresholdMessage),
        "USED %lu mAh / LIMIT %u mAh\nPLAN TO STOP",
        (unsigned long)telemetry.receiverCapacityMah,
        thresholds.maximumCapacityMah);
    setCondition(
        ALERT_TELEMETRY_CAPACITY,
        sensorAlarms && thresholds.capacityEnabled && batteryFresh &&
            telemetry.receiverCapacityMah >= thresholds.maximumCapacityMah,
        ALERT_SEVERITY_WARNING, 68, "CAPACITY LIMIT", thresholdMessage);
    snprintf(thresholdMessage, sizeof(thresholdMessage),
        "MOTOR %lu RPM / LIMIT %lu\nREDUCE THROTTLE",
        (unsigned long)telemetry.motorRpm,
        (unsigned long)thresholds.maximumRpmHundreds * 100UL);
    setCondition(
        ALERT_TELEMETRY_RPM,
        sensorAlarms && thresholds.rpmEnabled && rpmFresh &&
            telemetry.motorRpm >=
                (uint32_t)thresholds.maximumRpmHundreds * 100U,
        ALERT_SEVERITY_WARNING, 67, "RPM LIMIT", thresholdMessage);
    snprintf(thresholdMessage, sizeof(thresholdMessage),
        "GPS SPEED %.1f %s / LIMIT %.1f\nSLOW THE VEHICLE",
        TelemetryUnits::speed(telemetry.groundSpeedDeciKph),
        TelemetryUnits::speedUnit(),
        TelemetryUnits::speed(thresholds.maximumSpeedDeciKph));
    setCondition(
        ALERT_TELEMETRY_SPEED,
        sensorAlarms && thresholds.speedEnabled && gpsFresh &&
            telemetry.groundSpeedDeciKph >= thresholds.maximumSpeedDeciKph,
        ALERT_SEVERITY_WARNING, 66, "SPEED LIMIT", thresholdMessage);

    RxBatteryAlarmState measuredRxLevel = RX_ALARM_NORMAL;
    const bool rxBatteryNeedsConfiguration =
        modelAvailable && telemetryAvailable && telemetry.online &&
        telemetry.receiverBatteryValid && model.rxBattery.warningsEnabled &&
        model.rxBattery.cellCount == RX_BATTERY_CELLS_AUTO;
    if (
        modelAvailable && telemetryAvailable && telemetry.online &&
        telemetry.receiverBatteryValid && model.rxBattery.warningsEnabled &&
        !rxBatteryNeedsConfiguration
    ) {
        const uint32_t correctedMv =
            RxBatteryCalibration::correctedMillivolts(
                telemetry.receiverVoltageMv,
                model.rxBattery
            );
        const uint16_t perCell = RxBatteryCalibration::millivoltsPerCell(
            correctedMv,
            model.rxBattery
        );
        const uint16_t hysteresisMv = 75;
        if (
            rxBatteryLevel == RX_ALARM_CRITICAL &&
            perCell <= model.rxBattery.criticalMvPerCell + hysteresisMv
        ) {
            measuredRxLevel = RX_ALARM_CRITICAL;
        } else if (
            rxBatteryLevel == RX_ALARM_LOW &&
            perCell <= model.rxBattery.lowMvPerCell + hysteresisMv
        ) {
            measuredRxLevel = perCell <= model.rxBattery.criticalMvPerCell
                ? RX_ALARM_CRITICAL
                : RX_ALARM_LOW;
        } else if (perCell <= model.rxBattery.criticalMvPerCell) {
            measuredRxLevel = RX_ALARM_CRITICAL;
        } else if (perCell <= model.rxBattery.lowMvPerCell) {
            measuredRxLevel = RX_ALARM_LOW;
        }
    }
    if (rxBatteryNeedsConfiguration) {
        rxBatteryLevel = RX_ALARM_NORMAL;
        rxBatteryCandidate = RX_ALARM_NORMAL;
        rxBatteryCandidateSinceMs = now;
    } else if (measuredRxLevel != rxBatteryCandidate) {
        rxBatteryCandidate = measuredRxLevel;
        rxBatteryCandidateSinceMs = now;
    }
    if (
        !rxBatteryNeedsConfiguration &&
        measuredRxLevel != rxBatteryLevel &&
        now - rxBatteryCandidateSinceMs >= 1500
    ) rxBatteryLevel = measuredRxLevel;
    setCondition(
        ALERT_RX_BATTERY_CRITICAL,
        rxBatteryLevel == RX_ALARM_CRITICAL,
        ALERT_SEVERITY_CRITICAL,
        89,
        "RX BATTERY CRITICAL",
        "STOP THE VEHICLE SAFELY\nREPLACE OR CHARGE RX BATTERY"
    );
    setCondition(
        ALERT_RX_BATTERY_CONFIGURATION,
        rxBatteryNeedsConfiguration,
        ALERT_SEVERITY_WARNING,
        53,
        "SELECT RX BATTERY CELLS",
        "AUTO CANNOT IDENTIFY A DISCHARGED PACK\nSELECT 1S TO 8S FOR RX ALARMS"
    );
    setCondition(
        ALERT_RX_BATTERY_LOW,
        rxBatteryLevel == RX_ALARM_LOW,
        ALERT_SEVERITY_WARNING,
        63,
        "RX BATTERY LOW",
        "RECEIVER BATTERY IS LOW\nPLAN TO STOP SOON"
    );
    setCondition(
        ALERT_TIMER_COMPLETE,
        transmitterSettings.timerAlarmEnabled &&
            (timer1.expired || timer2.expired),
        ALERT_SEVERITY_WARNING,
        65,
        "TIMER COMPLETE",
        timer2.expired
            ? "TIMER 2 COUNTDOWN FINISHED\nDOUBLE TAP TO RESET"
            : "TIMER 1 COUNTDOWN FINISHED\nDOUBLE TAP TO RESET"
    );
    setCondition(
        ALERT_INACTIVITY,
        InactivityMonitor_warningActive(),
        ALERT_SEVERITY_WARNING,
        55,
        "RADIO INACTIVE",
        "NO CONTROL ACTIVITY DETECTED\nTURN OFF IF NOT IN USE"
    );

    const FirmwareUpdateNotice updateNotice = FirmwareUpdateManager_notice();
    char updateMessage[88];
    if (strcmp(updateNotice.previousVersion, "UNKNOWN") == 0) {
        snprintf(
            updateMessage,
            sizeof(updateMessage),
            "CURRENT VERSION v%s\nFIRMWARE HEALTH CHECK PASSED",
            updateNotice.currentVersion
        );
    } else {
        snprintf(
            updateMessage,
            sizeof(updateMessage),
            "CURRENT VERSION v%s\nUPDATED FROM v%s",
            updateNotice.currentVersion,
            updateNotice.previousVersion
        );
    }
    setCondition(
        ALERT_UPDATE_SUCCESS,
        updateNotice.result == FIRMWARE_UPDATE_RESULT_INSTALLED,
        ALERT_SEVERITY_INFO,
        30,
        "INSTALL SUCCESSFUL",
        updateMessage
    );
    snprintf(
        updateMessage,
        sizeof(updateMessage),
        "RESTORED v%s\nTHE NEW FIRMWARE DID NOT PASS STARTUP",
        updateNotice.currentVersion
    );
    setCondition(
        ALERT_UPDATE_ROLLBACK,
        updateNotice.result == FIRMWARE_UPDATE_RESULT_ROLLED_BACK,
        ALERT_SEVERITY_WARNING,
        82,
        "UPDATE ROLLED BACK",
        updateMessage
    );
}

void AlertCenter_acknowledgeCurrent() {
    if (queueCount == 0) return;
    markHistoryAcknowledged(queue[0].id);
    acknowledgedMask |= bitFor(queue[0].id);
    removeAt(0);
}

AlertSnapshot AlertCenter_current() {
    AlertSnapshot result;
    if (queueCount == 0) return result;
    result.visible = true;
    result.id = queue[0].id;
    result.severity = queue[0].severity;
    result.priority = queue[0].priority;
    result.remainingCount = queueCount;
    snprintf(result.title, sizeof(result.title), "%s", queue[0].title);
    snprintf(result.message, sizeof(result.message), "%s", queue[0].message);
    return result;
}

uint8_t AlertCenter_historyCount() {
    return historyCount;
}

bool AlertCenter_historyEntry(
    uint8_t newestFirstIndex,
    AlertHistoryEntry &out
) {
    if (newestFirstIndex >= historyCount) return false;
    out = history[newestFirstIndex];
    return true;
}

void AlertCenter_clearResolvedHistory() {
    uint8_t write = 0;
    for (uint8_t read = 0; read < historyCount; read++) {
        if (history[read].active) history[write++] = history[read];
    }
    historyCount = write;
}

void AlertCenter_clearHistory() {
    memset(history, 0, sizeof(history));
    historyCount = 0;
}
