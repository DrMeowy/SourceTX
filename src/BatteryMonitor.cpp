#include "BatteryMonitor.h"

#include <Adafruit_INA219.h>

#include "Config.h"
#include "CoreHardwareSettings.h"
#include "Debug.h"

static Adafruit_INA219 *ina219 = nullptr;
static bool batterySensorReady = false;

void BatteryMonitor_begin() {
    if (ina219 == nullptr) {
        ina219 = new Adafruit_INA219(
            CoreHardwareSettings_current().ina219Address
        );
    }
    batterySensorReady = ina219 != nullptr && ina219->begin();

    if (batterySensorReady) {
        DEBUG_PRINTLN("[SYSTEM] INA219 battery monitor ready");
    } else {
        DEBUG_PRINTLN("[WARN] INA219 battery monitor not found");
    }
}

BatterySnapshot BatteryMonitor_read() {
    BatterySnapshot snapshot;

    snapshot.sensorOk = batterySensorReady;

    if (!batterySensorReady) {
        snapshot.voltage = 0.0f;
        return snapshot;
    }

    float busVoltage = ina219->getBusVoltage_V();

    snapshot.voltage = busVoltage;

    return snapshot;
}

bool BatteryMonitor_isReady() {
    return batterySensorReady;
}
