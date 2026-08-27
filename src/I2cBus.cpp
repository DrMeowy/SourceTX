#include "I2cBus.h"

#include <Wire.h>

#include "Config.h"
#include "CoreHardwareSettings.h"
#include "Debug.h"

namespace {

bool ready = false;

}  // namespace

bool I2cBus_begin() {
    if (ready) return true;
    const CoreHardwareSettings &hardware = CoreHardwareSettings_current();
    ready = Wire.begin(
        hardware.i2cSdaPin,
        hardware.i2cSclPin,
        I2C_FREQUENCY_HZ
    );
    if (ready) {
        DEBUG_PRINTF(
            "[SYSTEM] Shared I2C ready: SDA %d, SCL %d, %luHz\n",
            hardware.i2cSdaPin,
            hardware.i2cSclPin,
            (unsigned long)I2C_FREQUENCY_HZ
        );
    } else {
        DEBUG_PRINTLN("[CRITICAL] Shared I2C initialization failed");
    }
    return ready;
}

bool I2cBus_isReady() {
    return ready;
}
