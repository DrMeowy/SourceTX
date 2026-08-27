#ifndef BATTERY_SAFETY_H
#define BATTERY_SAFETY_H

#include "Types.h"

enum BatteryAlarmLevel : uint8_t {
    BATTERY_ALARM_NORMAL = 0,
    BATTERY_ALARM_LOW,
    BATTERY_ALARM_CRITICAL,
    BATTERY_ALARM_SENSOR_MISSING
};

enum BatteryIdentificationState : uint8_t {
    BATTERY_IDENTIFICATION_UNAVAILABLE = 0,
    BATTERY_IDENTIFICATION_USB_ONLY,
    BATTERY_IDENTIFICATION_RESOLVED,
    BATTERY_IDENTIFICATION_AMBIGUOUS
};

struct BatterySafetySnapshot {
    bool sensorOk = false;
    bool warningsEnabled = true;
    bool alertVisible = false;
    float voltage = 0.0f;
    uint8_t percent = 0;
    uint8_t resolvedCellCount = 0;
    BatteryIdentificationState identification =
        BATTERY_IDENTIFICATION_UNAVAILABLE;
    bool requiresCellSelection = false;
    BatteryType configuredType = BATTERY_TYPE_AUTO;
    BatteryAlarmLevel level = BATTERY_ALARM_NORMAL;
    uint16_t millivoltsPerCell = 0;
};

void BatterySafety_begin();
void BatterySafety_update();
void BatterySafety_configure(const TransmitterSettings &settings);
void BatterySafety_dismissAlert();
BatterySafetySnapshot BatterySafety_snapshot();
TransmitterSettings BatterySafety_settings();
const char *BatterySafety_typeName(BatteryType type);

#endif
