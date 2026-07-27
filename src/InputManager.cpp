#include "InputManager.h"
#include "Config.h"
#include "Debug.h"
#include "RadioControlSettingsStore.h"
#include "RadioInputMap.h"
#include "TouchControlManager.h"

// ==========================================================
// INTERNAL STATE
// ==========================================================

static bool lastMidPressed = false;
static bool actionRawPressed = false;
static bool actionStablePressed = false;
static bool actionLongFired = false;
static bool actionShortPending = false;
static unsigned long actionChangedMs = 0;
static unsigned long actionPressedMs = 0;

// ==========================================================
// INIT
// ==========================================================

void InputManager_begin() {
    analogReadResolution(ADC_RESOLUTION_BITS);
    // Arduino-ESP32 3.x requires a pin to have an ADC bus before the per-pin
    // attenuation call. These pins have not been sampled yet, so configure the
    // ADC default globally instead of emitting a false "not analog" error.
    analogSetAttenuation(ADC_11db);

    InputManager_configureRadioInputs(RadioControlSettingsStore_defaults());

    pinMode(BUTTON_PIN, INPUT_PULLUP);

    actionRawPressed = digitalRead(BUTTON_PIN) == LOW;
    actionStablePressed = actionRawPressed;
    actionChangedMs = millis();
    actionPressedMs = actionStablePressed ? actionChangedMs : 0;

    pinMode(NAV_UP, INPUT_PULLUP);
    pinMode(NAV_DOWN, INPUT_PULLUP);
    pinMode(NAV_LEFT, INPUT_PULLUP);
    pinMode(NAV_RIGHT, INPUT_PULLUP);
    pinMode(NAV_MID, INPUT_PULLUP);

    DEBUG_PRINTLN("[SYSTEM] InputManager ready");
}

// ==========================================================
// READ INPUTS
// ==========================================================

void InputManager_configureRadioInputs(const RadioControlSettings &settings) {
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        const RadioInputSlotSettings &input = settings.inputs[slot];
        if (input.gpio < 0 || input.function == RADIO_INPUT_DISABLED) continue;
        pinMode(
            input.gpio,
            RadioInputMap_isDigital(input.function) ? INPUT_PULLUP : INPUT
        );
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
        } else if (RadioInputMap_isDigital(input.function)) {
            out.radioRaw[slot] = digitalRead(input.gpio) == LOW
                ? ADC_MAX_VALUE
                : 0;
        } else {
            out.radioRaw[slot] = analogRead(input.gpio);
        }
    }
}

void InputManager_readButtons(InputSnapshot &out) {
    out.navUp = digitalRead(NAV_UP) == LOW;
    out.navDown = digitalRead(NAV_DOWN) == LOW;
    out.navLeft = digitalRead(NAV_LEFT) == LOW;
    out.navRight = digitalRead(NAV_RIGHT) == LOW;
    out.navMid = digitalRead(NAV_MID) == LOW;
}

void InputManager_readAll(
    const RadioControlSettings &settings,
    InputSnapshot &out
) {
    InputManager_readRadioInputs(settings, out);
    InputManager_readButtons(out);
}

// ==========================================================
// MENU BUTTON HELPERS
// ==========================================================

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
    bool reading = digitalRead(NAV_MID) == LOW;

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
    return digitalRead(NAV_MID) == LOW;
}

void InputManager_updateActionButton() {
    const unsigned long now = millis();
    const bool rawPressed = digitalRead(BUTTON_PIN) == LOW;

    if (rawPressed != actionRawPressed) {
        actionRawPressed = rawPressed;
        actionChangedMs = now;
    }

    if (now - actionChangedMs >= 30 && rawPressed != actionStablePressed) {
        actionStablePressed = rawPressed;
        if (actionStablePressed) {
            actionPressedMs = now;
            actionLongFired = false;
        } else if (!actionLongFired) {
            actionShortPending = true;
        }
    }

    if (
        actionStablePressed &&
        !actionLongFired &&
        now - actionPressedMs >= ACTION_BUTTON_LONG_PRESS_MS
    ) {
        actionLongFired = true;
    }
}

bool InputManager_takeActionButtonShortPress() {
    const bool pending = actionShortPending;
    actionShortPending = false;
    return pending;
}
