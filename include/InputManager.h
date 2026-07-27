#ifndef INPUT_MANAGER_H
#define INPUT_MANAGER_H

#include <Arduino.h>
#include "Types.h"

// ==========================================================
// RAW INPUT SNAPSHOT
//
// This is hardware-level input only.
// It does not know about CRSF, channels, models, expo, rates, etc.
// ==========================================================

struct InputSnapshot {
    int radioRaw[RADIO_INPUT_SLOT_COUNT] = {0};

    bool navUp = false;
    bool navDown = false;
    bool navLeft = false;
    bool navRight = false;
    bool navMid = false;
};

// ==========================================================
// INIT / READ
// ==========================================================

void InputManager_begin();

void InputManager_configureRadioInputs(const RadioControlSettings &settings);
void InputManager_readRadioInputs(
    const RadioControlSettings &settings,
    InputSnapshot &out
);
void InputManager_readButtons(InputSnapshot &out);
void InputManager_readAll(
    const RadioControlSettings &settings,
    InputSnapshot &out
);

// ==========================================================
// MENU BUTTON HELPERS
// Active LOW button logic with repeat-on-hold
// ==========================================================

bool InputManager_isNavFired(int pin, ButtonState &state);
bool InputManager_isMidFired();
bool InputManager_isMidPressed();

// The action button uses release-to-fire for throttle hold. A long hold is
// reported separately so it cannot accidentally toggle throttle hold.
void InputManager_updateActionButton();
bool InputManager_takeActionButtonShortPress();

#endif
