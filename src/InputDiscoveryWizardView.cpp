#include "InputDiscoveryWizardView.h"

#include <stdio.h>

#include "RadioInputMap.h"
#include "UiManager.h"
#include "UiValueEditorView.h"

namespace {

bool isDigitalThreePosition(RadioInputFunction function) {
    return function == RADIO_INPUT_SWITCH_3POS_DIGITAL;
}

const char *baselineInstruction(RadioInputFunction function) {
    if (function == RADIO_INPUT_SWITCH_2POS) return "SWITCH FULLY OFF";
    if (function == RADIO_INPUT_BUTTON) return "RELEASE THE BUTTON";
    if (function == RADIO_INPUT_THROTTLE) return "LEAVE AT NEUTRAL";
    return "MOVE TO CENTER";
}

const char *captureInstruction(
    RadioInputFunction function,
    uint8_t step
) {
    if (function == RADIO_INPUT_STEERING) {
        static const char *const labels[] = {
            "TURN FULL LEFT", "RETURN TO CENTER", "TURN FULL RIGHT"
        };
        return labels[step];
    }
    if (function == RADIO_INPUT_THROTTLE) {
        static const char *const labels[] = {
            "FULL BRAKE / REVERSE", "RETURN TO NEUTRAL", "FULL THROTTLE"
        };
        return labels[step];
    }
    if (function == RADIO_INPUT_SWITCH_3POS_ANALOG ||
        function == RADIO_INPUT_SWITCH_3POS_DIGITAL) {
        static const char *const labels[] = {
            "MOVE FULLY UP", "MOVE ONE STEP TO CENTER", "MOVE FULLY DOWN"
        };
        return labels[step];
    }
    if (function == RADIO_INPUT_ANALOG) {
        static const char *const labels[] = {
            "MOVE TO MINIMUM", "RETURN TO CENTER", "MOVE TO MAXIMUM"
        };
        return labels[step];
    }
    if (function == RADIO_INPUT_SWITCH_2POS) return "SWITCH FULLY ON";
    return "PRESS AND HOLD BUTTON";
}

}  // namespace

void InputDiscoveryWizardView_showTypes(
    uint8_t outputChannel,
    const char *const labels[],
    uint8_t labelCount,
    int selectedIndex
) {
    char subtitle[72];
    snprintf(
        subtitle,
        sizeof(subtitle),
        "CH%02u  |  GLOBAL INPUT / MODEL ROUTE  |  RF PAUSED",
        (unsigned)outputChannel + 1U
    );
    UiManager_showMenuList(
        "CONTROL WIZARD",
        subtitle,
        labels,
        labelCount,
        selectedIndex,
        "HARDWARE IS SHARED; ROUTING IS PER MODEL"
    );
}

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
) {
    (void)captures;
    char controlValue[32];
    char sourceValue[40];
    char positionValue[48];
    snprintf(controlValue, sizeof(controlValue), "%s",
        automaticThreePosition && phase != INPUT_WIZARD_VIEW_REVIEW
            ? "3-POS SWITCH (AUTO)"
            : RadioInputMap_functionName(function));
    if (phase == INPUT_WIZARD_VIEW_REVIEW) {
        if (secondaryGpio >= 0) {
            snprintf(
                sourceValue,
                sizeof(sourceValue),
                "GPIO %d + GPIO %d",
                primaryGpio,
                secondaryGpio
            );
        } else {
            snprintf(sourceValue, sizeof(sourceValue), "GPIO %d", primaryGpio);
        }
        if (RadioInputMap_isAnalog(function)) {
            snprintf(
                positionValue,
                sizeof(positionValue),
                "ENDS + CENTER CAPTURED"
            );
        } else if (isDigitalThreePosition(function)) {
            snprintf(positionValue, sizeof(positionValue), "UP / CENTER / DOWN");
        } else {
            snprintf(positionValue, sizeof(positionValue), "OFF / ON");
        }
    } else {
        snprintf(sourceValue, sizeof(sourceValue), "AUTO DETECT");
        snprintf(
            positionValue,
            sizeof(positionValue),
            "%s",
            phase == INPUT_WIZARD_VIEW_BASELINE
                ? baselineInstruction(function)
                : captureInstruction(function, captureStep)
        );
    }

    UiValueEditorField fields[3] = {
        {"CONTROL TYPE", controlValue, 0, false},
        {"DETECTED SOURCE", sourceValue, 0, false},
        {
            phase == INPUT_WIZARD_VIEW_REVIEW ? "CAPTURE" : "NEXT POSITION",
            positionValue,
            0,
            false
        }
    };
    const UiValueEditorActions actions =
        phase == INPUT_WIZARD_VIEW_REVIEW
            ? UiValueEditorActions{"CANCEL", "SAVE", "RESTART"}
            : phase == INPUT_WIZARD_VIEW_BASELINE
                ? UiValueEditorActions{"TYPE", "START", "RESET"}
                : UiValueEditorActions{"TYPE", "CAPTURE", "RESTART"};
    char context[120];
    snprintf(
        context,
        sizeof(context),
        "CH%02u  |  GLOBAL INPUT  |  RF PAUSED  |  %s",
        (unsigned)outputChannel + 1U,
        status != nullptr && status[0] != '\0'
            ? status
            : "FOLLOW EACH STEP"
    );
    UiManager_showValueEditor(
        "CONTROL WIZARD",
        context,
        fields,
        3,
        0,
        actions
    );
}
