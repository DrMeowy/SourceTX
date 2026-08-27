#include "StatusIndicatorController.h"

#include <Arduino.h>
#include "esp32-hal-rgb-led.h"

#include "AlertCenter.h"
#include "BatterySafety.h"
#include "Debug.h"
#include "FeedbackController.h"
#include "HardwareProvisioningManager.h"
#include "ModelManager.h"
#include "SharedState.h"

namespace {

StatusIndicatorSnapshot state;
uint32_t lastUpdateMs = 0;
uint32_t lastConflictCheckMs = 0;

struct PinOutputCache {
    int8_t pin = -1;
    uint8_t duty = 0;
    bool valid = false;
};

PinOutputCache outputCache[4];

struct AddressableOutputCache {
    int8_t pin = -1;
    uint8_t red = 0;
    uint8_t green = 0;
    uint8_t blue = 0;
    bool valid = false;
};

AddressableOutputCache addressableCache;

void clearOutputCache() {
    for (PinOutputCache &output : outputCache) {
        output = PinOutputCache();
    }
    addressableCache = AddressableOutputCache();
}

bool inputUsesPin(int8_t gpio) {
    if (gpio < 0) return false;
    const RadioControlSettings controls =
        ModelManager_getRadioControlSettings();
    for (const RadioInputSlotSettings &input : controls.inputs) {
        if (input.gpio == gpio || input.secondaryGpio == gpio) return true;
    }
    return false;
}

uint8_t scaled(uint8_t value) {
    return (uint8_t)((uint16_t)value *
        state.settings.brightnessPercent / 100U);
}

void writePin(int8_t pin, uint8_t value) {
    if (pin < 0) return;
    const uint8_t duty = state.settings.activeHigh
        ? scaled(value)
        : (uint8_t)(255U - scaled(value));
    PinOutputCache *available = nullptr;
    for (PinOutputCache &output : outputCache) {
        if (output.valid && output.pin == pin) {
            if (output.duty == duty) return;
            available = &output;
            break;
        }
        if (!output.valid && available == nullptr) available = &output;
    }
    analogWrite(pin, duty);
    if (available != nullptr) {
        available->pin = pin;
        available->duty = duty;
        available->valid = true;
    }
}

void writeAddressable(uint8_t red, uint8_t green, uint8_t blue) {
    const int8_t pin = state.settings.monoPin;
    if (pin < 0) return;
    red = scaled(red);
    green = scaled(green);
    blue = scaled(blue);
    if (addressableCache.valid && addressableCache.pin == pin &&
        addressableCache.red == red && addressableCache.green == green &&
        addressableCache.blue == blue) return;
    rgbLedWrite((uint8_t)pin, red, green, blue);
    addressableCache.pin = pin;
    addressableCache.red = red;
    addressableCache.green = green;
    addressableCache.blue = blue;
    addressableCache.valid = true;
}

void allOff() {
    if (state.settings.mode == STATUS_INDICATOR_RGB_ADDRESSABLE) {
        writeAddressable(0, 0, 0);
    } else if (state.settings.mode == STATUS_INDICATOR_MONO) {
        writePin(state.settings.monoPin, 0);
    } else if (state.settings.mode == STATUS_INDICATOR_RGB_PWM) {
        writePin(state.settings.redPin, 0);
        writePin(state.settings.greenPin, 0);
        writePin(state.settings.bluePin, 0);
    }
}

void releasePin(int8_t pin) {
    if (pin < 0) return;
    // pinMode() releases an attached LEDC bus in Arduino-ESP32 3.x and is
    // also silent when the pin was never attached.
    pinMode(pin, INPUT);
}

void releaseCurrentPins() {
    allOff();
    if (state.settings.mode == STATUS_INDICATOR_MONO ||
        state.settings.mode == STATUS_INDICATOR_RGB_ADDRESSABLE) {
        releasePin(state.settings.monoPin);
    } else if (state.settings.mode == STATUS_INDICATOR_RGB_PWM) {
        releasePin(state.settings.redPin);
        releasePin(state.settings.greenPin);
        releasePin(state.settings.bluePin);
    }
}

bool hasConflict(const StatusIndicatorSettings &settings) {
    if (settings.mode == STATUS_INDICATOR_MONO ||
        settings.mode == STATUS_INDICATOR_RGB_ADDRESSABLE) {
        return HardwareProvisioningManager_isCoreOrCrsfPin(settings.monoPin) ||
            inputUsesPin(settings.monoPin) ||
            FeedbackController_usesPin(settings.monoPin);
    }
    if (settings.mode == STATUS_INDICATOR_RGB_PWM) {
        return HardwareProvisioningManager_isCoreOrCrsfPin(settings.redPin) ||
            HardwareProvisioningManager_isCoreOrCrsfPin(settings.greenPin) ||
            HardwareProvisioningManager_isCoreOrCrsfPin(settings.bluePin) ||
            inputUsesPin(settings.redPin) ||
            inputUsesPin(settings.greenPin) ||
            inputUsesPin(settings.bluePin) ||
            FeedbackController_usesPin(settings.redPin) ||
            FeedbackController_usesPin(settings.greenPin) ||
            FeedbackController_usesPin(settings.bluePin);
    }
    return false;
}

void setRgb(uint8_t red, uint8_t green, uint8_t blue) {
    if (state.settings.mode == STATUS_INDICATOR_RGB_ADDRESSABLE) {
        writeAddressable(red, green, blue);
    } else {
        writePin(state.settings.redPin, red);
        writePin(state.settings.greenPin, green);
        writePin(state.settings.bluePin, blue);
    }
}

void attachCurrentPins() {
    if (state.settings.mode == STATUS_INDICATOR_MONO) {
        pinMode(state.settings.monoPin, OUTPUT);
    } else if (state.settings.mode == STATUS_INDICATOR_RGB_PWM) {
        pinMode(state.settings.redPin, OUTPUT);
        pinMode(state.settings.greenPin, OUTPUT);
        pinMode(state.settings.bluePin, OUTPUT);
    }
    clearOutputCache();
    allOff();
}

}  // namespace

void StatusIndicatorController_begin() {
    StatusIndicatorSettings settings;
    if (!StatusIndicatorSettings_load(settings)) {
        settings = StatusIndicatorSettings_defaults();
    }
    state = StatusIndicatorSnapshot();
    StatusIndicatorController_configure(settings);
    DEBUG_PRINTF(
        "[SYSTEM] Status indicator: %s\n",
        state.configured ? "ready" :
            (state.pinConflict ? "pin conflict" : "off")
    );
}

void StatusIndicatorController_configure(
    const StatusIndicatorSettings &newSettings
) {
    releaseCurrentPins();
    clearOutputCache();
    state.settings = newSettings;
    StatusIndicatorSettings_sanitize(state.settings);
    state.pinConflict = hasConflict(state.settings);
    state.configured = state.settings.mode != STATUS_INDICATOR_OFF &&
        !state.pinConflict;
    lastUpdateMs = 0;
    lastConflictCheckMs = 0;
    if (!state.configured) return;

    attachCurrentPins();
}

void StatusIndicatorController_update() {
    if (state.settings.mode == STATUS_INDICATOR_OFF) return;
    const uint32_t now = millis();
    if (lastUpdateMs != 0 && now - lastUpdateMs < 50U) return;
    lastUpdateMs = now;

    // Radio inputs take priority over indicator PWM after map changes.
    if (lastConflictCheckMs == 0 || now - lastConflictCheckMs >= 250U) {
        lastConflictCheckMs = now;
        const bool conflict = hasConflict(state.settings);
        if (conflict && !state.pinConflict) {
            releaseCurrentPins();
            clearOutputCache();
            state.pinConflict = true;
            state.configured = false;
            DEBUG_PRINTLN(
                "[SYSTEM] Status indicator disabled: radio-input pin conflict"
            );
        } else if (!conflict && state.pinConflict) {
            state.pinConflict = false;
            state.configured = true;
            attachCurrentPins();
            DEBUG_PRINTLN("[SYSTEM] Status indicator pin conflict cleared");
        }
    }
    if (!state.configured) return;

    const BatterySafetySnapshot battery = BatterySafety_snapshot();
    TelemetryState telemetry;
    const bool linked = SharedState_getTelemetry(telemetry, 0) &&
        telemetry.online;

    // Normal operation is steady. Link state changes the RGB
    // color, but does not turn a single LED into a distracting link flasher.
    bool on = true;
    uint8_t red = 0;
    uint8_t green = linked ? 255 : 0;
    uint8_t blue = linked ? 0 : 180;
    const AlertSnapshot alert = AlertCenter_current();

    if (battery.warningsEnabled && battery.level == BATTERY_ALARM_LOW) {
        on = ((now / 400U) & 1U) == 0;
        red = 255;
        green = 95;
        blue = 0;
    } else if (battery.warningsEnabled &&
               battery.level == BATTERY_ALARM_CRITICAL) {
        on = ((now / 150U) & 1U) == 0;
        red = 255;
        green = 0;
        blue = 0;
    } else if (alert.visible &&
               alert.severity == ALERT_SEVERITY_CRITICAL) {
        on = ((now / 150U) & 1U) == 0;
        red = 255;
        green = 0;
        blue = 0;
    } else if (alert.visible &&
               alert.severity == ALERT_SEVERITY_WARNING) {
        on = ((now / 400U) & 1U) == 0;
        red = 255;
        green = 95;
        blue = 0;
    }

    if (state.settings.mode == STATUS_INDICATOR_MONO) {
        writePin(state.settings.monoPin, on ? 255 : 0);
    } else {
        setRgb(on ? red : 0, on ? green : 0, on ? blue : 0);
    }
}

StatusIndicatorSnapshot StatusIndicatorController_snapshot() {
    return state;
}

bool StatusIndicatorController_usesPin(int8_t gpio) {
    if (gpio < 0 || state.settings.mode == STATUS_INDICATOR_OFF) return false;
    if (state.settings.mode == STATUS_INDICATOR_MONO ||
        state.settings.mode == STATUS_INDICATOR_RGB_ADDRESSABLE) {
        return state.settings.monoPin == gpio;
    }
    return state.settings.redPin == gpio || state.settings.greenPin == gpio ||
        state.settings.bluePin == gpio;
}
