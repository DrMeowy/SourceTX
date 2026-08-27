#ifndef BATTERY_MONITOR_H
#define BATTERY_MONITOR_H

#include <Arduino.h>

struct BatterySnapshot {
    bool sensorOk = false;
    float voltage = 0.0f;
};

// INA219 measurements.
void BatteryMonitor_begin();

BatterySnapshot BatteryMonitor_read();

bool BatteryMonitor_isReady();

#endif
