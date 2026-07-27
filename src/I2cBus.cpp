#include "I2cBus.h"

#include <Wire.h>

#include "Config.h"
#include "Debug.h"

namespace {

bool ready = false;

}  // namespace

bool I2cBus_begin() {
    if (ready) return true;
    ready = Wire.begin(I2C_SDA, I2C_SCL, I2C_FREQUENCY_HZ);
    if (ready) {
        DEBUG_PRINTF(
            "[SYSTEM] Shared I2C ready: SDA %d, SCL %d, %luHz\n",
            I2C_SDA,
            I2C_SCL,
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
