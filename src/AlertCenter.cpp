#include "AlertCenter.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "BatterySafety.h"
#include "ControlRouter.h"
#include "ModelManager.h"
#include "SharedState.h"
#include "StartupPreflight.h"
#include "RuntimeSupervisor.h"
#include "ModelTimer.h"
#include "InactivityMonitor.h"
#include "FeedbackController.h"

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
uint32_t telemetryLostSinceMs = 0;
uint32_t lowLinkSinceMs = 0;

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
    telemetryLostSinceMs = 0;
    lowLinkSinceMs = 0;
    AlertCenter_update();
}

void AlertCenter_update() {
    const uint32_t now = millis();
    if (lastUpdateMs != 0 && now - lastUpdateMs < 100) return;
    lastUpdateMs = now;

    ModelConfig model;
    uint8_t modelIndex = 1;
    ControlRouteValidation validation;
    bool modelAvailable = SharedState_getActiveModel(model, modelIndex, 0);
    if (modelAvailable) validation = ControlRouter_validateModel(model);

    const bool calibrationInvalid = modelAvailable &&
        (validation.issues & CONTROL_ROUTE_CALIBRATION_INVALID) != 0;
    const bool modelInvalid = !modelAvailable ||
        (validation.issues & CONTROL_ROUTE_ENDPOINTS_INVALID) != 0 ||
        (validation.issues & CONTROL_ROUTE_SOURCE_INVALID) != 0 ||
        validation.steeringAssignments == 0 ||
        validation.throttleAssignments == 0;

    setCondition(
        ALERT_CALIBRATION_INVALID,
        calibrationInvalid,
        ALERT_SEVERITY_CRITICAL,
        100,
        "CALIBRATION INVALID",
        "OUTPUT REMAINS LOCKED\nOPEN BASIC > CALIBRATION"
    );
    setCondition(
        ALERT_MODEL_INVALID,
        modelInvalid,
        ALERT_SEVERITY_CRITICAL,
        95,
        "MODEL CONFIG ERROR",
        "CHECK CHANNEL MAP, INPUTS\nAND ENDPOINTS"
    );

    const StartupPreflightSnapshot preflight = StartupPreflight_snapshot();
    setCondition(
        ALERT_THROTTLE_UNSAFE,
        !preflight.accepted && !preflight.throttleSafe,
        ALERT_SEVERITY_CRITICAL,
        85,
        "CENTER THROTTLE",
        "THROTTLE OUTPUT IS LOCKED\nCENTER CONTROL TO CONTINUE"
    );
    setCondition(
        ALERT_STORAGE_RECOVERED,
        !ModelManager_isActiveModelStorageHealthy(),
        ALERT_SEVERITY_WARNING,
        70,
        "MODEL RECOVERED",
        "STORAGE CHECK FAILED\nSAFE DEFAULTS WERE RESTORED"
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
        "CHANNEL STATE CONTENTION\nCHECK SYSTEM DIAGNOSTICS"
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
    TelemetryState telemetry;
    const bool telemetryAvailable = SharedState_getTelemetry(telemetry, 0);
    if (telemetryAvailable && telemetry.online) {
        telemetryWasOnline = true;
        telemetryLostSinceMs = 0;
    } else if (telemetryWasOnline && telemetryLostSinceMs == 0) {
        telemetryLostSinceMs = now;
    }
    if (telemetryAvailable && telemetry.online && telemetry.lq <= 20) {
        if (lowLinkSinceMs == 0) lowLinkSinceMs = now;
    } else if (
        !telemetryAvailable ||
        !telemetry.online ||
        telemetry.lq >= 30
    ) {
        lowLinkSinceMs = 0;
    }
    setCondition(
        ALERT_TELEMETRY_LOST,
        transmitterSettings.telemetryAlarmsEnabled &&
            telemetryWasOnline && telemetryLostSinceMs != 0 &&
            now - telemetryLostSinceMs >= 1500,
        ALERT_SEVERITY_WARNING,
        72,
        "TELEMETRY LOST",
        "RECEIVER TELEMETRY STOPPED\nCONTROL LINK MAY BE DEGRADED"
    );
    setCondition(
        ALERT_LINK_QUALITY,
        transmitterSettings.telemetryAlarmsEnabled &&
            lowLinkSinceMs != 0 && now - lowLinkSinceMs >= 1500,
        ALERT_SEVERITY_WARNING,
        73,
        "LINK QUALITY LOW",
        "LINK QUALITY BELOW 20%\nREDUCE RANGE OR CHECK ANTENNAS"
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
