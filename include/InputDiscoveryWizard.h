#ifndef INPUT_DISCOVERY_WIZARD_H
#define INPUT_DISCOVERY_WIZARD_H

#include "Types.h"

typedef void (*InputDiscoveryWizard_SetScreenFn)(UiScreen screen);
typedef void (*InputDiscoveryWizard_RedrawFn)();

void InputDiscoveryWizard_begin(
    InputDiscoveryWizard_SetScreenFn setScreenFn,
    InputDiscoveryWizard_RedrawFn redrawFn
);
bool InputDiscoveryWizard_open(uint8_t outputChannel);
bool InputDiscoveryWizard_ownsScreen(UiScreen screen);
void InputDiscoveryWizard_render(UiScreen screen);
void InputDiscoveryWizard_update();
void InputDiscoveryWizard_handleInput(
    UiScreen screen,
    bool up,
    bool down,
    bool mid
);
void InputDiscoveryWizard_handleTouch(UiScreen screen, int actionOrItem);
void InputDiscoveryWizard_handleFocus(UiScreen screen, int itemIndex);
void InputDiscoveryWizard_handleBack(UiScreen screen);
bool InputDiscoveryWizard_takeFinished();

#endif
