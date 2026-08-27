#ifndef ALERT_CENTER_H
#define ALERT_CENTER_H

#include <stdint.h>

enum AlertSeverity : uint8_t {
    ALERT_SEVERITY_INFO = 0,
    ALERT_SEVERITY_WARNING,
    ALERT_SEVERITY_CRITICAL
};

enum AlertId : uint8_t {
    ALERT_CALIBRATION_INVALID = 0,
    ALERT_MODEL_INVALID,
    ALERT_BATTERY_CRITICAL,
    ALERT_THROTTLE_UNSAFE,
    ALERT_THROTTLE_HOLD_STARTUP,
    ALERT_ARM_SWITCH_STARTUP,
    ALERT_STORAGE_RECOVERED,
    ALERT_BATTERY_LOW,
    ALERT_BATTERY_SENSOR,
    ALERT_BATTERY_CONFIGURATION,
    ALERT_CONTROL_PIPELINE,
    ALERT_CONTROL_TIMING,
    ALERT_LOW_MEMORY,
    ALERT_TIMER_COMPLETE,
    ALERT_INACTIVITY,
    ALERT_TELEMETRY_LOST,
    ALERT_LINK_QUALITY,
    ALERT_RX_BATTERY_LOW,
    ALERT_RX_BATTERY_CRITICAL,
    ALERT_RX_BATTERY_CONFIGURATION,
    ALERT_UPDATE_SUCCESS,
    ALERT_UPDATE_ROLLBACK,
    ALERT_TELEMETRY_TEMPERATURE,
    ALERT_TELEMETRY_CURRENT,
    ALERT_TELEMETRY_CAPACITY,
    ALERT_TELEMETRY_RPM,
    ALERT_TELEMETRY_SPEED,
    ALERT_RECEIVER_MODEL_MISMATCH,
    ALERT_RECEIVER_DISCONNECTED,
    ALERT_ID_COUNT
};

constexpr uint8_t ALERT_HISTORY_CAPACITY = 12;

struct AlertHistoryEntry {
    AlertId id = ALERT_CALIBRATION_INVALID;
    AlertSeverity severity = ALERT_SEVERITY_INFO;
    uint32_t timestampSeconds = 0;
    bool active = false;
    bool acknowledged = false;
    char title[28] = {0};
};

struct AlertSnapshot {
    bool visible = false;
    AlertId id = ALERT_CALIBRATION_INVALID;
    AlertSeverity severity = ALERT_SEVERITY_INFO;
    uint8_t priority = 0;
    uint8_t remainingCount = 0;
    char title[28] = {0};
    char message[88] = {0};
};

void AlertCenter_begin();
void AlertCenter_update();
void AlertCenter_acknowledgeCurrent();
AlertSnapshot AlertCenter_current();
uint8_t AlertCenter_historyCount();
bool AlertCenter_historyEntry(uint8_t newestFirstIndex, AlertHistoryEntry &out);
void AlertCenter_clearResolvedHistory();
void AlertCenter_clearHistory();

#endif
