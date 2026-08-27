#include "InputDiscoveryWizard.h"

#include <stdio.h>
#include <string.h>

#include "InputDiscoveryScanner.h"
#include "InputDiscoveryMapping.h"
#include "InputDiscoveryWizardView.h"
#include "ModelManager.h"
#include "RadioInputMap.h"
#include "RuntimeSafety.h"
#include "SharedState.h"
#include "StartupPreflight.h"
#include "UiGlobalActions.h"
#include "UiManager.h"
#include "UiValueEditorView.h"

namespace {

enum PendingWork : uint8_t {
    PENDING_NONE = 0,
    PENDING_BASELINE,
    PENDING_CAPTURE,
    PENDING_SAVE
};

enum ThreePositionProbe : uint8_t {
    THREE_POS_PROBE_NONE = 0,
    THREE_POS_PROBE_DIGITAL,
    THREE_POS_PROBE_ANALOG
};

constexpr RadioInputFunction AVAILABLE_TYPES[] = {
    RADIO_INPUT_STEERING,
    RADIO_INPUT_THROTTLE,
    RADIO_INPUT_ANALOG,
    RADIO_INPUT_SWITCH_2POS,
    // A single wizard choice probes the two-contact digital topology first, then falls back to a
    // resistor-ladder analog capture when no contacts can be confirmed.
    RADIO_INPUT_SWITCH_3POS_ANALOG,
    RADIO_INPUT_BUTTON,
    RADIO_INPUT_ARM_SWITCH
};
constexpr uint8_t AVAILABLE_TYPE_COUNT =
    sizeof(AVAILABLE_TYPES) / sizeof(AVAILABLE_TYPES[0]);
constexpr int MINIMUM_ANALOG_TRAVEL = ADC_MAX_VALUE / 4;

InputDiscoveryWizard_SetScreenFn setScreen = nullptr;
InputDiscoveryWizard_RedrawFn redraw = nullptr;
RadioControlSettings originalInputs;
ModelConfig originalModel;
uint8_t modelIndex = 1;
uint8_t targetChannel = 0;
int8_t currentSlot = -1;
RadioInputFunction selectedFunction = RADIO_INPUT_DISABLED;
InputDiscoveryWizardViewPhase phase = INPUT_WIZARD_VIEW_BASELINE;
PendingWork pending = PENDING_NONE;
uint8_t captureStep = 0;
int captures[3] = {0, ADC_MAX_VALUE / 2, ADC_MAX_VALUE};
int8_t primaryGpio = -1;
int8_t secondaryGpio = -1;
bool scannerActive = false;
bool finished = false;
bool configurationGateOwned = false;
bool automaticThreePosition = false;
ThreePositionProbe threePositionProbe = THREE_POS_PROBE_NONE;
uint8_t digitalProbeMisses = 0;
bool replacementApproved = false;
bool replacementPromptVisible = false;
int selectedTypeIndex = 0;
RadioInputFunction typeValues[AVAILABLE_TYPE_COUNT];
const char *typeLabels[AVAILABLE_TYPE_COUNT] = {nullptr};
char typeLabelStorage[AVAILABLE_TYPE_COUNT][40] = {{0}};
uint8_t typeCount = 0;
char statusText[128] = {0};

void draw() {
    if (redraw != nullptr) redraw();
}

void navigate(UiScreen screen) {
    if (setScreen != nullptr) setScreen(screen);
    draw();
}

int8_t firstFreeSlot(const RadioControlSettings &settings) {
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        const RadioInputSlotSettings &input = settings.inputs[slot];
        if (input.gpio == -1 && input.function == RADIO_INPUT_DISABLED) {
            return slot;
        }
    }
    return -1;
}

bool hasReusablePhysicalInput(const RadioControlSettings &settings) {
    for (const RadioInputSlotSettings &input : settings.inputs) {
        if (input.gpio >= 0 && input.function != RADIO_INPUT_DISABLED) {
            return true;
        }
    }
    return false;
}

bool isDigitalThreePosition(RadioInputFunction function) {
    return function == RADIO_INPUT_SWITCH_3POS_DIGITAL;
}

void buildTypeOptions() {
    typeCount = 0;
    for (uint8_t index = 0; index < AVAILABLE_TYPE_COUNT; index++) {
        const RadioInputFunction function = AVAILABLE_TYPES[index];
        typeValues[typeCount] = function;
        const int8_t savedSlot =
            function == RADIO_INPUT_STEERING ||
            function == RADIO_INPUT_THROTTLE
                ? RadioInputMap_findFunction(originalInputs, function)
                : -1;
        if (savedSlot >= 0) {
            snprintf(
                typeLabelStorage[typeCount],
                sizeof(typeLabelStorage[typeCount]),
                "%s (GLOBAL GPIO %d)",
                RadioInputMap_functionName(function),
                originalInputs.inputs[savedSlot].gpio
            );
        } else {
            snprintf(
                typeLabelStorage[typeCount],
                sizeof(typeLabelStorage[typeCount]),
                "%s",
                function == RADIO_INPUT_SWITCH_3POS_ANALOG
                    ? "3-POS SWITCH (AUTO)"
                    : function == RADIO_INPUT_ANALOG
                        ? "KNOB / POTENTIOMETER"
                        : function == RADIO_INPUT_BUTTON
                            ? "MOMENTARY BUTTON"
                            : RadioInputMap_functionName(function)
            );
        }
        typeLabels[typeCount] = typeLabelStorage[typeCount];
        typeCount++;
    }
    if (selectedTypeIndex >= typeCount) selectedTypeIndex = 0;
}

void releaseScanner(const RadioControlSettings &restore) {
    if (!scannerActive) return;
    InputDiscoveryScanner_end(restore);
    scannerActive = false;
}

void releaseConfigurationGate() {
    if (!configurationGateOwned) return;
    if (StartupPreflight_isAccepted()) {
        StartupPreflight_requireRecheck();
    }
    RuntimeSafety_setConfigurationInhibit(false);
    configurationGateOwned = false;
}

void closeToMap(bool didFinish) {
    if (replacementPromptVisible) UiManager_hideConfirmation();
    if (scannerActive && didFinish) {
        const RadioControlSettings committedInputs =
            ModelManager_getRadioControlSettings();
        releaseScanner(committedInputs);
    } else {
        releaseScanner(originalInputs);
    }
    releaseConfigurationGate();
    finished = didFinish;
    pending = PENDING_NONE;
    replacementPromptVisible = false;
    replacementApproved = false;
    navigate(SCREEN_BASIC_INPUT_EDIT);
}

bool reuseSavedPrimaryControl(RadioInputFunction function) {
    if (function != RADIO_INPUT_STEERING &&
        function != RADIO_INPUT_THROTTLE) return false;

    const int8_t savedSlot = RadioInputMap_findFunction(
        originalInputs,
        function
    );
    if (savedSlot < 0) return false;

    const RadioInputSlotSettings &saved = originalInputs.inputs[savedSlot];
    selectedFunction = function;
    automaticThreePosition = false;
    threePositionProbe = THREE_POS_PROBE_NONE;
    primaryGpio = saved.gpio;
    secondaryGpio = saved.secondaryGpio;
    captures[0] = saved.minimum;
    captures[1] = saved.center;
    captures[2] = saved.maximum;
    phase = INPUT_WIZARD_VIEW_REVIEW;
    snprintf(
        statusText,
        sizeof(statusText),
        "USING GLOBAL GPIO %d",
        saved.gpio
    );
    pending = PENDING_NONE;
    navigate(SCREEN_BASIC_INPUT_WIZARD_CAPTURE);
    return true;
}

void returnToTypes() {
    releaseScanner(originalInputs);
    selectedFunction = RADIO_INPUT_DISABLED;
    automaticThreePosition = false;
    threePositionProbe = THREE_POS_PROBE_NONE;
    digitalProbeMisses = 0;
    replacementApproved = false;
    replacementPromptVisible = false;
    phase = INPUT_WIZARD_VIEW_BASELINE;
    pending = PENDING_NONE;
    statusText[0] = '\0';
    navigate(SCREEN_BASIC_INPUT_WIZARD_TYPE);
}

void beginSelectedType(RadioInputFunction function) {
    releaseScanner(originalInputs);
    if (reuseSavedPrimaryControl(function)) return;
    automaticThreePosition =
        function == RADIO_INPUT_SWITCH_3POS_ANALOG;
    threePositionProbe = automaticThreePosition
        ? THREE_POS_PROBE_DIGITAL
        : THREE_POS_PROBE_NONE;
    selectedFunction = automaticThreePosition
        ? RADIO_INPUT_SWITCH_3POS_DIGITAL
        : function;
    digitalProbeMisses = 0;
    replacementApproved = false;
    replacementPromptVisible = false;
    phase = INPUT_WIZARD_VIEW_BASELINE;
    captureStep = 0;
    primaryGpio = -1;
    secondaryGpio = -1;
    captures[0] = 0;
    captures[1] = ADC_MAX_VALUE / 2;
    captures[2] = ADC_MAX_VALUE;
    pending = PENDING_NONE;
    statusText[0] = '\0';
    scannerActive = InputDiscoveryScanner_begin(
        originalInputs,
        currentSlot,
        threePositionProbe == THREE_POS_PROBE_ANALOG ||
            RadioInputMap_isAnalog(selectedFunction)
    );
    if (!scannerActive) {
        snprintf(statusText, sizeof(statusText), "NO COMPATIBLE FREE GPIO");
    }
    navigate(SCREEN_BASIC_INPUT_WIZARD_CAPTURE);
}

void describeDetectionFailure(InputDiscoveryResultCode code) {
    if (code == INPUT_DISCOVERY_AMBIGUOUS) {
        snprintf(statusText, sizeof(statusText), "MULTIPLE GPIOS MOVED - RETRY");
    } else if (code == INPUT_DISCOVERY_INVALID_SEQUENCE) {
        snprintf(
            statusText,
            sizeof(statusText),
            "NO STABLE FULL TRAVEL - START AGAIN"
        );
    } else if (code == INPUT_DISCOVERY_NO_CANDIDATES) {
        snprintf(statusText, sizeof(statusText), "NO COMPATIBLE FREE GPIO");
    } else {
        snprintf(statusText, sizeof(statusText), "NO CLEAR MOVEMENT - RETRY");
    }
}

void fallBackToAnalogThreePosition() {
    releaseScanner(originalInputs);
    selectedFunction = RADIO_INPUT_SWITCH_3POS_ANALOG;
    threePositionProbe = THREE_POS_PROBE_ANALOG;
    digitalProbeMisses = 0;
    phase = INPUT_WIZARD_VIEW_BASELINE;
    captureStep = 0;
    primaryGpio = -1;
    secondaryGpio = -1;
    captures[0] = 0;
    captures[1] = ADC_MAX_VALUE / 2;
    captures[2] = ADC_MAX_VALUE;
    scannerActive = InputDiscoveryScanner_begin(
        originalInputs,
        currentSlot,
        true
    );
    snprintf(
        statusText,
        sizeof(statusText),
        scannerActive
            ? "NO TWO-CONTACT SWITCH - TRYING ANALOG"
            : "NO ANALOG-CAPABLE GPIO FOUND"
    );
    draw();
}

bool retryOrFallBackFromDigital(InputDiscoveryResultCode code) {
    if (!automaticThreePosition ||
        threePositionProbe != THREE_POS_PROBE_DIGITAL ||
        code == INPUT_DISCOVERY_AMBIGUOUS) return false;
    digitalProbeMisses++;
    if (digitalProbeMisses < 2) {
        snprintf(
            statusText,
            sizeof(statusText),
            "NO DIGITAL CONTACT - RETRY ONCE"
        );
        draw();
        return true;
    }
    fallBackToAnalogThreePosition();
    return true;
}

void processBaseline() {
    if (!scannerActive || !InputDiscoveryScanner_captureBaseline()) {
        snprintf(statusText, sizeof(statusText), "BASELINE CAPTURE FAILED");
        draw();
        return;
    }
    phase = INPUT_WIZARD_VIEW_CAPTURE;
    captureStep = 0;
    snprintf(statusText, sizeof(statusText), "READY - FOLLOW THE STEP");
    draw();
}

bool validateAnalogCaptures() {
    const int first = captures[0];
    const int center = captures[1];
    const int last = captures[2];
    const int minimum = first < last ? first : last;
    const int maximum = first > last ? first : last;
    return maximum - minimum >= MINIMUM_ANALOG_TRAVEL &&
        minimum < center && center < maximum;
}

void processAnalogCapture() {
    if (!InputDiscoveryScanner_captureAnalogPosition(captureStep)) {
        snprintf(statusText, sizeof(statusText), "ADC CAPTURE FAILED - RETRY");
        draw();
        return;
    }

    if (captureStep < 2) {
        captureStep++;
        snprintf(
            statusText,
            sizeof(statusText),
            captureStep == 1
                ? "FIRST POSITION CAPTURED"
                : "CENTER CAPTURED"
        );
        draw();
        return;
    }

    const InputDiscoveryResult result =
        InputDiscoveryScanner_resolveAnalogMotion();
    if (result.code != INPUT_DISCOVERY_FOUND) {
        captureStep = 0;
        primaryGpio = -1;
        describeDetectionFailure(result.code);
        draw();
        return;
    }
    primaryGpio = result.gpio;
    for (uint8_t position = 0; position < 3; position++) {
        if (!InputDiscoveryScanner_readAnalogCapture(
                primaryGpio,
                position,
                captures[position]
            )) {
            captureStep = 0;
            primaryGpio = -1;
            snprintf(statusText, sizeof(statusText), "ADC CAPTURE LOST - RETRY");
            draw();
            return;
        }
    }
    if (!validateAnalogCaptures()) {
        captureStep = 0;
        primaryGpio = -1;
        snprintf(statusText, sizeof(statusText), "INVALID TRAVEL - START AGAIN");
        draw();
        return;
    }
    phase = INPUT_WIZARD_VIEW_REVIEW;
    snprintf(statusText, sizeof(statusText), "CALIBRATION READY TO SAVE");
    draw();
}

void processDigitalCapture() {
    if (!isDigitalThreePosition(selectedFunction)) {
        const InputDiscoveryResult result =
            InputDiscoveryScanner_detectChange();
        if (result.code != INPUT_DISCOVERY_FOUND) {
            describeDetectionFailure(result.code);
            draw();
            return;
        }
        primaryGpio = result.gpio;
        phase = INPUT_WIZARD_VIEW_REVIEW;
        snprintf(statusText, sizeof(statusText), "GPIO %d READY TO SAVE", primaryGpio);
        draw();
        return;
    }

    if (captureStep == 0) {
        const InputDiscoveryResult result =
            InputDiscoveryScanner_detectChange();
        if (result.code != INPUT_DISCOVERY_FOUND) {
            if (retryOrFallBackFromDigital(result.code)) return;
            describeDetectionFailure(result.code);
            draw();
            return;
        }
        digitalProbeMisses = 0;
        primaryGpio = result.gpio;
        captureStep = 1;
        snprintf(statusText, sizeof(statusText), "UP CONTACT: GPIO %d", primaryGpio);
        draw();
        return;
    }

    int primaryState = 0;
    if (!InputDiscoveryScanner_read(primaryGpio, primaryState)) {
        snprintf(statusText, sizeof(statusText), "PRIMARY GPIO READ FAILED");
        draw();
        return;
    }
    if (captureStep == 1) {
        if (primaryState != 0) {
            snprintf(statusText, sizeof(statusText), "MOVE SWITCH TO CENTER");
            draw();
            return;
        }
        captureStep = 2;
        snprintf(statusText, sizeof(statusText), "CENTER CONFIRMED");
        draw();
        return;
    }

    if (primaryState != 0) {
        snprintf(statusText, sizeof(statusText), "UP CONTACT STILL ACTIVE");
        draw();
        return;
    }
    const InputDiscoveryResult result =
        InputDiscoveryScanner_detectChange(primaryGpio);
    if (result.code != INPUT_DISCOVERY_FOUND) {
        if (retryOrFallBackFromDigital(result.code)) return;
        describeDetectionFailure(result.code);
        draw();
        return;
    }
    digitalProbeMisses = 0;
    secondaryGpio = result.gpio;
    phase = INPUT_WIZARD_VIEW_REVIEW;
    snprintf(
        statusText,
        sizeof(statusText),
        "GPIO %d + %d READY",
        primaryGpio,
        secondaryGpio
    );
    draw();
}

void processCapture() {
    if (!scannerActive) {
        snprintf(statusText, sizeof(statusText), "SCANNER NOT READY");
        draw();
        return;
    }
    if (RadioInputMap_isAnalog(selectedFunction)) processAnalogCapture();
    else processDigitalCapture();
}

InputDiscoveryMappingResult commitMapping() {
    InputDiscoveryMappingRequest request;
    request.modelIndex = modelIndex;
    request.targetChannel = targetChannel;
    request.currentSlot = currentSlot;
    request.function = selectedFunction;
    request.primaryGpio = primaryGpio;
    request.secondaryGpio = secondaryGpio;
    request.captures[0] = captures[0];
    request.captures[1] = captures[1];
    request.captures[2] = captures[2];
    request.replacementApproved = replacementApproved;

    const InputDiscoveryMappingResult result =
        InputDiscoveryMapping_commit(
            originalInputs,
            originalModel,
            request,
            statusText,
            sizeof(statusText)
        );
    if (result == INPUT_MAPPING_NEEDS_REPLACEMENT_CONFIRMATION) {
        replacementPromptVisible = true;
        UiManager_showConfirmation(
            "GLOBAL INPUT CONFLICT",
            statusText,
            "REPLACE",
            true,
            true
        );
    } else if (result == INPUT_MAPPING_SAVED) {
        replacementApproved = false;
    }
    return result;
}

void processSave() {
    const InputDiscoveryMappingResult result = commitMapping();
    if (result == INPUT_MAPPING_NEEDS_REPLACEMENT_CONFIRMATION) return;
    if (result != INPUT_MAPPING_SAVED) {
        draw();
        return;
    }
    closeToMap(true);
}

void restartCapture() {
    beginSelectedType(
        automaticThreePosition
            ? RADIO_INPUT_SWITCH_3POS_ANALOG
            : selectedFunction
    );
}

}  // namespace

void InputDiscoveryWizard_begin(
    InputDiscoveryWizard_SetScreenFn setScreenFn,
    InputDiscoveryWizard_RedrawFn redrawFn
) {
    setScreen = setScreenFn;
    redraw = redrawFn;
}

bool InputDiscoveryWizard_open(uint8_t outputChannel) {
    if (outputChannel >= CRSF_CHANNEL_COUNT) return false;
    originalInputs = ModelManager_getRadioControlSettings();
    if (!SharedState_getActiveModel(originalModel, modelIndex)) return false;
    targetChannel = outputChannel;
    currentSlot = RadioInputMap_sourceToSlot(
        originalModel.channels[targetChannel].source
    );
    if (currentSlot < 0 && firstFreeSlot(originalInputs) < 0 &&
        !hasReusablePhysicalInput(originalInputs)) return false;

    if (SharedState_getSystemMode() != SYSTEM_MODE_TX) return false;
    RuntimeSafety_setConfigurationInhibit(true);
    configurationGateOwned = true;
    selectedFunction = RADIO_INPUT_DISABLED;
    selectedTypeIndex = 0;
    phase = INPUT_WIZARD_VIEW_BASELINE;
    pending = PENDING_NONE;
    finished = false;
    automaticThreePosition = false;
    threePositionProbe = THREE_POS_PROBE_NONE;
    digitalProbeMisses = 0;
    replacementApproved = false;
    replacementPromptVisible = false;
    statusText[0] = '\0';
    navigate(SCREEN_BASIC_INPUT_WIZARD_TYPE);
    return true;
}

bool InputDiscoveryWizard_ownsScreen(UiScreen screen) {
    return screen == SCREEN_BASIC_INPUT_WIZARD_TYPE ||
        screen == SCREEN_BASIC_INPUT_WIZARD_CAPTURE;
}

void InputDiscoveryWizard_render(UiScreen screen) {
    if (screen == SCREEN_BASIC_INPUT_WIZARD_TYPE) {
        buildTypeOptions();
        InputDiscoveryWizardView_showTypes(
            targetChannel,
            typeLabels,
            typeCount,
            selectedTypeIndex
        );
    } else if (screen == SCREEN_BASIC_INPUT_WIZARD_CAPTURE) {
        InputDiscoveryWizardView_showCapture(
            targetChannel,
            selectedFunction,
            phase,
            captureStep,
            primaryGpio,
            secondaryGpio,
            captures,
            statusText,
            automaticThreePosition
        );
    }
}

void InputDiscoveryWizard_update() {
    if (pending == PENDING_NONE) return;
    const PendingWork work = pending;
    pending = PENDING_NONE;
    if (work == PENDING_BASELINE) processBaseline();
    else if (work == PENDING_CAPTURE) processCapture();
    else if (work == PENDING_SAVE) processSave();
}

void InputDiscoveryWizard_handleInput(
    UiScreen screen,
    bool up,
    bool down,
    bool mid
) {
    if (screen == SCREEN_BASIC_INPUT_WIZARD_TYPE) {
        buildTypeOptions();
        if (typeCount == 0) return;
        if (up) selectedTypeIndex =
            (selectedTypeIndex + typeCount - 1) % typeCount;
        else if (down) selectedTypeIndex =
            (selectedTypeIndex + 1) % typeCount;
        else if (mid) beginSelectedType(typeValues[selectedTypeIndex]);
        if (up || down) draw();
        return;
    }
    if (screen != SCREEN_BASIC_INPUT_WIZARD_CAPTURE || !mid ||
        pending != PENDING_NONE) return;
    pending = phase == INPUT_WIZARD_VIEW_BASELINE
        ? PENDING_BASELINE
        : phase == INPUT_WIZARD_VIEW_CAPTURE
            ? PENDING_CAPTURE
            : PENDING_SAVE;
}

void InputDiscoveryWizard_handleTouch(UiScreen screen, int actionOrItem) {
    if (replacementPromptVisible) {
        if (actionOrItem == UI_GLOBAL_ACTION_DIALOG_CONFIRM) {
            UiManager_hideConfirmation();
            replacementPromptVisible = false;
            replacementApproved = true;
            if (pending == PENDING_NONE) pending = PENDING_SAVE;
        } else if (
            actionOrItem == UI_GLOBAL_ACTION_DIALOG_CANCEL ||
            actionOrItem == UI_GLOBAL_ACTION_BACK
        ) {
            UiManager_hideConfirmation();
            replacementPromptVisible = false;
            replacementApproved = false;
            snprintf(
                statusText,
                sizeof(statusText),
                "CONFLICT CANCELLED - NO CHANGES MADE"
            );
            draw();
        }
        return;
    }
    if (screen == SCREEN_BASIC_INPUT_WIZARD_TYPE) {
        buildTypeOptions();
        if (actionOrItem < 0 || actionOrItem >= typeCount) return;
        selectedTypeIndex = actionOrItem;
        beginSelectedType(typeValues[selectedTypeIndex]);
        return;
    }
    if (screen != SCREEN_BASIC_INPUT_WIZARD_CAPTURE) return;
    if (actionOrItem == UI_VALUE_ACTION_DECREMENT) {
        if (phase == INPUT_WIZARD_VIEW_REVIEW) closeToMap(false);
        else returnToTypes();
    } else if (actionOrItem == UI_VALUE_ACTION_INCREMENT) {
        restartCapture();
    } else if (actionOrItem == UI_VALUE_ACTION_SAVE &&
        pending == PENDING_NONE) {
        pending = phase == INPUT_WIZARD_VIEW_BASELINE
            ? PENDING_BASELINE
            : phase == INPUT_WIZARD_VIEW_CAPTURE
                ? PENDING_CAPTURE
                : PENDING_SAVE;
    }
}

void InputDiscoveryWizard_handleFocus(UiScreen screen, int itemIndex) {
    if (screen != SCREEN_BASIC_INPUT_WIZARD_TYPE) return;
    buildTypeOptions();
    if (itemIndex >= 0 && itemIndex < typeCount) {
        selectedTypeIndex = itemIndex;
    }
}

void InputDiscoveryWizard_handleBack(UiScreen screen) {
    if (replacementPromptVisible) {
        UiManager_hideConfirmation();
        replacementPromptVisible = false;
        replacementApproved = false;
        draw();
        return;
    }
    if (screen == SCREEN_BASIC_INPUT_WIZARD_CAPTURE) returnToTypes();
    else if (screen == SCREEN_BASIC_INPUT_WIZARD_TYPE) closeToMap(false);
}

bool InputDiscoveryWizard_takeFinished() {
    const bool result = finished;
    finished = false;
    return result;
}
