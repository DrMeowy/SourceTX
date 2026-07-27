#ifndef BATTERY_MONITOR_H
#define BATTERY_MONITOR_H

#include <Arduino.h>

// ==========================================================
// BATTERY SNAPSHOT
// ==========================================================

struct BatterySnapshot {
    bool sensorOk = false;
    float voltage = 0.0f;
};

// ==========================================================
// BATTERY MONITOR
// Uses INA219 over I2C
// ==========================================================

void BatteryMonitor_begin();

BatterySnapshot BatteryMonitor_read();

bool BatteryMonitor_isReady();

#endif
