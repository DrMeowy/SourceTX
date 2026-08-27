#include "TouchController.h"

#include <Arduino.h>
#include <Wire.h>

#include "Config.h"
#include "CoreHardwareSettings.h"
#include "Debug.h"
#include "DisplayConfig.h"
#include "DisplayOrientation.h"
#include "I2cBus.h"

namespace {

constexpr uint8_t REG_DEVICE_MODE = 0x00;
constexpr uint8_t REG_CHIP_ID = 0xA3;
constexpr uint8_t REG_FIRMWARE_ID = 0xA6;
constexpr uint8_t TOUCH_DATA_BYTES = 7;
constexpr uint32_t RESET_PREPARE_SETTLE_MS = 10;
constexpr uint32_t RESET_RELEASE_BOOT_MS = 220;

bool ready = false;
bool resetPrepared = false;
bool lastPressed = false;
uint32_t lastProbeMs = 0;
uint8_t loggedPresses = 0;

bool readRegisters(uint8_t startRegister, uint8_t *data, size_t length) {
    if (data == nullptr || length == 0 || !I2cBus_isReady()) return false;

    const uint8_t address = CoreHardwareSettings_current().touchAddress;
    Wire.beginTransmission(address);
    Wire.write(startRegister);
    if (Wire.endTransmission(false) != 0) return false;

    const size_t received = Wire.requestFrom(
        address,
        (uint8_t)length,
        (uint8_t)true
    );
    if (received != length) {
        while (Wire.available()) Wire.read();
        return false;
    }
    for (size_t index = 0; index < length; index++) {
        data[index] = (uint8_t)Wire.read();
    }
    return true;
}

void transformPoint(uint16_t rawX, uint16_t rawY, TouchPoint &point) {
    int32_t x = rawX;
    int32_t y = rawY;
    switch (DisplayOrientation_current()) {
        case DISPLAY_ORIENTATION_LANDSCAPE_FLIPPED:
            x = rawY;
            y = TOUCH_RAW_WIDTH - 1 - rawX;
            break;
        case DISPLAY_ORIENTATION_PORTRAIT_LEFT:
            x = TOUCH_RAW_WIDTH - 1 - rawX;
            y = TOUCH_RAW_HEIGHT - 1 - rawY;
            break;
        case DISPLAY_ORIENTATION_LANDSCAPE:
            x = TOUCH_RAW_HEIGHT - 1 - rawY;
            y = rawX;
            break;
        case DISPLAY_ORIENTATION_PORTRAIT_RIGHT:
        default:
            break;
    }

    point.x = (int16_t)constrain(x, 0, DisplayConfig_width() - 1);
    point.y = (int16_t)constrain(y, 0, DisplayConfig_height() - 1);
}

}  // namespace

void TouchController_prepareBoot() {
#if DISPLAY_HAS_TOUCH
    const CoreHardwareSettings &hardware = CoreHardwareSettings_current();
    pinMode(hardware.touchResetPin, OUTPUT);
    digitalWrite(hardware.touchResetPin, LOW);
    pinMode(hardware.touchInterruptPin, INPUT_PULLUP);
    resetPrepared = true;
#endif
}

bool TouchController_begin() {
#if !DISPLAY_HAS_TOUCH
    return false;
#else
    if (!I2cBus_isReady()) {
        DEBUG_PRINTLN("[WARN] Touch unavailable: shared I2C is not ready");
        return false;
    }

    if (!resetPrepared) {
        TouchController_prepareBoot();
        delay(RESET_PREPARE_SETTLE_MS);
    }
    const CoreHardwareSettings &hardware = CoreHardwareSettings_current();
    digitalWrite(hardware.touchResetPin, HIGH);
    delay(RESET_RELEASE_BOOT_MS);

    uint8_t chipId = 0;
    uint8_t firmwareId = 0;
    ready = readRegisters(REG_CHIP_ID, &chipId, 1);
    if (ready) readRegisters(REG_FIRMWARE_ID, &firmwareId, 1);

    if (ready) {
        DEBUG_PRINTF(
            "[SYSTEM] FocalTech touch ready: addr 0x%02X, chip 0x%02X, fw 0x%02X\n",
            hardware.touchAddress,
            chipId,
            firmwareId
        );
    } else {
        DEBUG_PRINTF(
            "[WARN] FocalTech touch not found at I2C 0x%02X\n",
            hardware.touchAddress
        );
    }
    return ready;
#endif
}

bool TouchController_isReady() {
    return ready;
}

bool TouchController_read(TouchPoint &point) {
    point.pressed = false;
    if (!ready) return false;

    const uint32_t now = millis();
    const bool interruptActive = digitalRead(
        CoreHardwareSettings_current().touchInterruptPin
    ) == LOW;
    const bool fallbackDue = now - lastProbeMs >= TOUCH_FALLBACK_POLL_MS;
    if (!interruptActive && !lastPressed && !fallbackDue) return true;
    lastProbeMs = now;

    uint8_t data[TOUCH_DATA_BYTES] = {0};
    if (!readRegisters(REG_DEVICE_MODE, data, sizeof(data))) {
        lastPressed = false;
        return false;
    }

    const uint8_t touches = data[2] & 0x0F;
    const uint8_t event = (data[3] >> 6) & 0x03;
    point.pressed = touches > 0 && event != 1;
    if (point.pressed) {
        const uint16_t rawX = ((uint16_t)(data[3] & 0x0F) << 8) | data[4];
        const uint16_t rawY = ((uint16_t)(data[5] & 0x0F) << 8) | data[6];
        transformPoint(rawX, rawY, point);

        if (!lastPressed && loggedPresses < 8) {
            DEBUG_PRINTF(
                "[TOUCH] raw %u,%u -> screen %d,%d\n",
                rawX,
                rawY,
                point.x,
                point.y
            );
            loggedPresses++;
        }
    }
    lastPressed = point.pressed;
    return true;
}
