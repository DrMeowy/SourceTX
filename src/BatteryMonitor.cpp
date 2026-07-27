#include "BatteryMonitor.h"

#include <Adafruit_INA219.h>

#include "Config.h"
#include "Debug.h"

// ==========================================================
// INTERNAL STATE
// ==========================================================

static Adafruit_INA219 ina219;
static bool batterySensorReady = false;

// ==========================================================
// BEGIN
// ==========================================================

void BatteryMonitor_begin() {
    batterySensorReady = ina219.begin();

    if (batterySensorReady) {
        DEBUG_PRINTLN("[SYSTEM] INA219 battery monitor ready");
    } else {
        DEBUG_PRINTLN("[WARN] INA219 battery monitor not found");
    }
}

// ==========================================================
// READ
// ==========================================================

BatterySnapshot BatteryMonitor_read() {
    BatterySnapshot snapshot;

    snapshot.sensorOk = batterySensorReady;

    if (!batterySensorReady) {
        snapshot.voltage = 0.0f;
        return snapshot;
    }

    float busVoltage = ina219.getBusVoltage_V();

    snapshot.voltage = busVoltage;

    return snapshot;
}

bool BatteryMonitor_isReady() {
    return batterySensorReady;
}
