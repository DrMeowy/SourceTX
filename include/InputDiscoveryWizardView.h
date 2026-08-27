#ifndef INPUT_DISCOVERY_WIZARD_VIEW_H
#define INPUT_DISCOVERY_WIZARD_VIEW_H

#include "Types.h"

enum InputDiscoveryWizardViewPhase : uint8_t {
    INPUT_WIZARD_VIEW_BASELINE = 0,
    INPUT_WIZARD_VIEW_CAPTURE,
    INPUT_WIZARD_VIEW_REVIEW
};

void InputDiscoveryWizardView_showTypes(
    uint8_t outputChannel,
    const char *const labels[],
    uint8_t labelCount,
    int selectedIndex
);

void InputDiscoveryWizardView_showCapture(
    uint8_t outputChannel,
    RadioInputFunction function,
    InputDiscoveryWizardViewPhase phase,
    uint8_t captureStep,
    int8_t primaryGpio,
    int8_t secondaryGpio,
    const int captures[3],
    const char *status,
    bool automaticThreePosition
);

#endif
