#ifndef INPUT_MANAGER_H
#define INPUT_MANAGER_H

#include <Arduino.h>
#include "Types.h"

// Raw input snapshot
// This is hardware-level input only. It does not know about CRSF, channels, models, expo, rates, etc.

struct InputSnapshot {
    int radioRaw[RADIO_INPUT_SLOT_COUNT] = {0};

    bool navUp = false;
    bool navDown = false;
    bool navLeft = false;
    bool navRight = false;
    bool navMid = false;
};

// Init / read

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

// Menu button helpers
// Active LOW button logic with repeat-on-hold

bool InputManager_isNavFired(int pin, ButtonState &state);
bool InputManager_isMidFired();
bool InputManager_isMidPressed();
int8_t InputManager_navUpPin();
int8_t InputManager_navDownPin();
int8_t InputManager_navLeftPin();
int8_t InputManager_navRightPin();
int8_t InputManager_navConfirmPin();

#endif
