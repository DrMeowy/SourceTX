#include "InputManager.h"
#include "Config.h"
#include "Debug.h"
#include "CoreHardwareSettings.h"
#include "RadioControlSettingsStore.h"
#include "RadioInputMap.h"
#include "TouchControlManager.h"

static bool lastMidPressed = false;

struct DigitalInputState {
    int8_t gpio = -1;
    bool initialized = false;
    bool rawPressed = false;
    bool stablePressed = false;
    uint32_t changedAtMs = 0;
};

static DigitalInputState radioDigitalPrimaryStates[RADIO_INPUT_SLOT_COUNT];
static DigitalInputState radioDigitalSecondaryStates[RADIO_INPUT_SLOT_COUNT];

static bool readDebouncedDigital(DigitalInputState &state, int gpio) {
    const bool pressed = digitalRead(gpio) == LOW;
    const uint32_t now = millis();
    if (!state.initialized || state.gpio != gpio) {
        state.gpio = (int8_t)gpio;
        state.initialized = true;
        state.rawPressed = pressed;
        state.stablePressed = pressed;
        state.changedAtMs = now;
        return pressed;
    }
    if (pressed != state.rawPressed) {
        state.rawPressed = pressed;
        state.changedAtMs = now;
    }
    if (state.stablePressed != state.rawPressed &&
        now - state.changedAtMs >= RADIO_DIGITAL_DEBOUNCE_MS) {
        state.stablePressed = state.rawPressed;
    }
    return state.stablePressed;
}

static int readConditionedAnalog(int gpio) {
    static_assert(
        ADC_TRIMMED_SAMPLE_COUNT >= 3,
        "Trimmed ADC sampling requires at least three readings"
    );

    // Discard the first conversion after selecting the channel so the ADC sample/hold capacitor can settle when
    // the preceding slot used another GPIO. All retained readings still occur inside this control frame.
    (void)analogRead(gpio);

    int minimum = ADC_MAX_VALUE;
    int maximum = 0;
    int32_t sum = 0;
    for (uint8_t sample = 0; sample < ADC_TRIMMED_SAMPLE_COUNT; sample++) {
        const int value = analogRead(gpio);
        if (value < minimum) minimum = value;
        if (value > maximum) maximum = value;
        sum += value;
    }
    return (int)((sum - minimum - maximum) /
        (ADC_TRIMMED_SAMPLE_COUNT - 2));
}

// Init

void InputManager_begin() {
    analogReadResolution(ADC_RESOLUTION_BITS);
    // Configure global attenuation before pins are attached to the ADC bus.
    analogSetAttenuation(ADC_11db);

    InputManager_configureRadioInputs(RadioControlSettingsStore_defaults());

    const CoreHardwareSettings &hardware = CoreHardwareSettings_current();
    pinMode(hardware.navigationUpPin, INPUT_PULLUP);
    pinMode(hardware.navigationDownPin, INPUT_PULLUP);
    pinMode(hardware.navigationLeftPin, INPUT_PULLUP);
    pinMode(hardware.navigationRightPin, INPUT_PULLUP);
    pinMode(hardware.navigationConfirmPin, INPUT_PULLUP);

    DEBUG_PRINTLN("[SYSTEM] InputManager ready");
}

void InputManager_configureRadioInputs(const RadioControlSettings &settings) {
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        const RadioInputSlotSettings &input = settings.inputs[slot];
        if (input.gpio < 0 || input.function == RADIO_INPUT_DISABLED) continue;

    // pinMode() releases prior Arduino-ESP32 peripheral ownership.
        pinMode(
            input.gpio,
            RadioInputMap_isDigital(input.function) ? INPUT_PULLUP : INPUT
        );
        if (RadioInputMap_usesSecondaryGpio(input.function) &&
            input.secondaryGpio >= 0) {
            pinMode(input.secondaryGpio, INPUT_PULLUP);
        }
    }
}

void InputManager_readRadioInputs(
    const RadioControlSettings &settings,
    InputSnapshot &out
) {
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        const RadioInputSlotSettings &input = settings.inputs[slot];
        if (input.gpio == RADIO_INPUT_GPIO_TOUCH) {
            out.radioRaw[slot] =
                TouchControlManager_rawForInputSlot(slot);
        } else if (input.gpio < 0 || input.function == RADIO_INPUT_DISABLED) {
            out.radioRaw[slot] = ADC_MAX_VALUE / 2;
        } else if (RadioInputMap_usesSecondaryGpio(input.function)) {
            if (input.secondaryGpio < 0) {
                out.radioRaw[slot] = ADC_MAX_VALUE / 2;
                continue;
            }
            const bool position1 = readDebouncedDigital(
                radioDigitalPrimaryStates[slot],
                input.gpio
            );
            const bool position3 = readDebouncedDigital(
                radioDigitalSecondaryStates[slot],
                input.secondaryGpio
            );
            // Both switch contacts active is invalid; report center.
            if (position1 && position3) {
                out.radioRaw[slot] = RADIO_INPUT_INVALID_DIGITAL_STATE;
            } else if (position1) out.radioRaw[slot] = 0;
            else if (!position1 && position3) {
                out.radioRaw[slot] = ADC_MAX_VALUE;
            } else {
                out.radioRaw[slot] = ADC_MAX_VALUE / 2;
            }
        } else if (RadioInputMap_isDigital(input.function)) {
            out.radioRaw[slot] = readDebouncedDigital(
                radioDigitalPrimaryStates[slot],
                input.gpio
            )
                ? ADC_MAX_VALUE
                : 0;
        } else {
            out.radioRaw[slot] = readConditionedAnalog(input.gpio);
        }
    }
}

void InputManager_readButtons(InputSnapshot &out) {
    const CoreHardwareSettings &hardware = CoreHardwareSettings_current();
    out.navUp = digitalRead(hardware.navigationUpPin) == LOW;
    out.navDown = digitalRead(hardware.navigationDownPin) == LOW;
    out.navLeft = digitalRead(hardware.navigationLeftPin) == LOW;
    out.navRight = digitalRead(hardware.navigationRightPin) == LOW;
    out.navMid = digitalRead(hardware.navigationConfirmPin) == LOW;
}

void InputManager_readAll(
    const RadioControlSettings &settings,
    InputSnapshot &out
) {
    InputManager_readRadioInputs(settings, out);
    InputManager_readButtons(out);
}

// Menu button helpers

bool InputManager_isNavFired(int pin, ButtonState &state) {
    bool reading = digitalRead(pin) == LOW;
    unsigned long now = millis();

    if (reading) {
        if (!state.isPressed) {
            state.isPressed = true;
            state.pressTime = now;
            state.lastFire = now;
            return true;
        }

        // Hold repeat
        if (now - state.pressTime > 600) {
            if (now - state.lastFire > 250) {
                state.lastFire = now;
                return true;
            }
        }
    } else {
        state.isPressed = false;
    }

    return false;
}

bool InputManager_isMidFired() {
    bool reading = digitalRead(InputManager_navConfirmPin()) == LOW;

    if (reading && !lastMidPressed) {
        lastMidPressed = true;
        return true;
    }

    if (!reading) {
        lastMidPressed = false;
    }

    return false;
}

bool InputManager_isMidPressed() {
    return digitalRead(InputManager_navConfirmPin()) == LOW;
}

int8_t InputManager_navUpPin() {
    return CoreHardwareSettings_current().navigationUpPin;
}

int8_t InputManager_navDownPin() {
    return CoreHardwareSettings_current().navigationDownPin;
}

int8_t InputManager_navLeftPin() {
    return CoreHardwareSettings_current().navigationLeftPin;
}

int8_t InputManager_navRightPin() {
    return CoreHardwareSettings_current().navigationRightPin;
}

int8_t InputManager_navConfirmPin() {
    return CoreHardwareSettings_current().navigationConfirmPin;
}
