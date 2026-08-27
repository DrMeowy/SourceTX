#include "InputCalibrationEditor.h"

#include <stdio.h>

#include "ModelManager.h"
#include "RadioInputMap.h"
#include "SharedState.h"
#include "StartupPreflight.h"
#include "UiManager.h"
#include "UiValueEditorView.h"

namespace {

InputCalibrationEditor_SetScreenFn setScreen = nullptr;
InputCalibrationEditor_RedrawFn redraw = nullptr;
RadioControlSettings working;
uint8_t slot = 0;
uint8_t captureStep = 0;
int captures[3] = {0, ADC_MAX_VALUE / 2, ADC_MAX_VALUE};
bool captured[3] = {false, false, false};
bool finished = false;
bool validationError = false;
uint32_t cachedAtMs = 0;
int cachedRaw = ADC_MAX_VALUE / 2;

const char *calibrationTitle(RadioInputFunction function) {
    switch (function) {
        case RADIO_INPUT_STEERING:    return "GLOBAL STEERING CAL.";
        case RADIO_INPUT_THROTTLE:    return "GLOBAL THROTTLE CAL.";
        case RADIO_INPUT_SWITCH_3POS_ANALOG:
        case RADIO_INPUT_DRIVE_MODE_3POS_ANALOG:
            return "GLOBAL 3-POS ANALOG CAL.";
        case RADIO_INPUT_SWITCH_3POS_DIGITAL:
        case RADIO_INPUT_DRIVE_MODE_3POS_DIGITAL:
            return "GLOBAL 3-POS SETUP";
        default:                      return "GLOBAL CONTROL CAL.";
    }
}

const char *stepLabel(RadioInputFunction function, uint8_t step) {
    if (function == RADIO_INPUT_STEERING) {
        static const char *const LABELS[] = {
            "TURN FULL LEFT", "RETURN TO CENTER", "TURN FULL RIGHT"
        };
        return LABELS[step];
    }
    if (function == RADIO_INPUT_THROTTLE) {
        static const char *const LABELS[] = {
            "BRAKE / REVERSE", "RETURN TO NEUTRAL", "FULL THROTTLE"
        };
        return LABELS[step];
    }
    if (function == RADIO_INPUT_SWITCH_3POS_ANALOG ||
        function == RADIO_INPUT_SWITCH_3POS_DIGITAL ||
        function == RADIO_INPUT_DRIVE_MODE_3POS_ANALOG ||
        function == RADIO_INPUT_DRIVE_MODE_3POS_DIGITAL) {
        static const char *const LABELS[] = {
            "POSITION 1", "CENTER POSITION", "POSITION 3"
        };
        return LABELS[step];
    }
    static const char *const LABELS[] = {
        "MOVE TO MINIMUM", "RETURN TO CENTER", "MOVE TO MAXIMUM"
    };
    return LABELS[step];
}

bool readLive(int &value) {
    RcChannelState snapshot;
    if (SharedState_getRcSnapshot(snapshot, pdMS_TO_TICKS(2))) {
        cachedRaw = snapshot.rawInputs[slot];
        cachedAtMs = millis();
    }
    if (cachedAtMs == 0 || millis() - cachedAtMs > 100U) return false;
    value = cachedRaw;
    return true;
}

void draw() {
    if (redraw != nullptr) redraw();
}

void leave() {
    if (setScreen != nullptr) setScreen(SCREEN_BASIC_INPUT_EDIT);
    draw();
}

bool allCaptured() {
    return captured[0] && captured[1] && captured[2];
}

int signalMeter(int raw) {
    if (ADC_MAX_VALUE <= 0) return 0;
    const int bounded = constrain(raw, 0, ADC_MAX_VALUE);
    return (bounded * 200 + ADC_MAX_VALUE / 2) / ADC_MAX_VALUE - 100;
}

void captureOrSave() {
    if (!allCaptured()) {
        int live;
        if (!readLive(live)) return;
        validationError = false;
        captures[captureStep] = live;
        captured[captureStep] = true;
        if (captureStep < 2) captureStep++;
        draw();
        return;
    }

    const int first = captures[0];
    const int last = captures[2];
    const int minimum = first < last ? first : last;
    const int maximum = first > last ? first : last;
    const int center = captures[1];
    if (minimum < 0 || maximum > ADC_MAX_VALUE ||
        !(minimum < center && center < maximum)) {
        captured[0] = captured[1] = captured[2] = false;
        captureStep = 0;
        validationError = true;
        draw();
        return;
    }

    RadioInputSlotSettings &input = working.inputs[slot];
    input.minimum = minimum;
    input.center = center;
    input.maximum = maximum;
    input.calibratedInverted = first > last;
    if (!ModelManager_saveRadioControlSettings(working)) return;
    StartupPreflight_requireRecheck();
    finished = true;
    leave();
}

}  // namespace

void InputCalibrationEditor_begin(
    InputCalibrationEditor_SetScreenFn setScreenFn,
    InputCalibrationEditor_RedrawFn redrawFn
) {
    setScreen = setScreenFn;
    redraw = redrawFn;
}

bool InputCalibrationEditor_open(uint8_t inputSlot) {
    working = ModelManager_getRadioControlSettings();
    if (inputSlot >= RADIO_INPUT_SLOT_COUNT) return false;
    const RadioInputSlotSettings &input = working.inputs[inputSlot];
    if (input.gpio < 0) return false;
    const bool analogCalibration =
        RadioInputMap_isAnalog(input.function) &&
        RadioInputMap_isAnalogCapableGpio(input.gpio);
    const bool digital3PosSetup =
        RadioInputMap_usesSecondaryGpio(input.function) &&
        input.secondaryGpio >= 0;
    if (!analogCalibration && !digital3PosSetup) return false;
    slot = inputSlot;
    captures[0] = input.minimum;
    captures[1] = input.center;
    captures[2] = input.maximum;
    captured[0] = captured[1] = captured[2] = false;
    captureStep = 0;
    cachedAtMs = 0;
    finished = false;
    validationError = false;
    if (setScreen != nullptr) setScreen(SCREEN_BASIC_INPUT_CALIBRATION);
    draw();
    return true;
}

bool InputCalibrationEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_BASIC_INPUT_CALIBRATION;
}

void InputCalibrationEditor_render() {
    const RadioInputFunction function = working.inputs[slot].function;
    const bool reviewing = allCaptured();
    int live = cachedRaw;
    const bool liveAvailable = readLive(live);
    char values[3][24];
    UiValueEditorField fields[3];
    for (uint8_t index = 0; index < 3; index++) {
        if (!reviewing && index == captureStep && liveAvailable) {
            snprintf(values[index], sizeof(values[index]), "LIVE SIGNAL");
        } else if (captured[index]) {
            snprintf(values[index], sizeof(values[index]), "CAPTURED");
        } else {
            snprintf(values[index], sizeof(values[index]), "---");
        }
        const bool showSignal = captured[index] ||
            (!reviewing && index == captureStep && liveAvailable);
        const int signal = captured[index]
            ? captures[index]
            : (index == captureStep ? live : 0);
        fields[index] = {
            stepLabel(function, index),
            values[index],
            signalMeter(signal),
            showSignal
        };
    }
    char stepContext[64];
    char context[104];
    const RadioInputSlotSettings &input = working.inputs[slot];
    if (validationError) {
        snprintf(
            stepContext,
            sizeof(stepContext),
            "%s",
            RadioInputMap_usesSecondaryGpio(input.function)
                ? "INVALID STATES - CHECK BOTH CONTACTS"
                : "CENTER MUST BE BETWEEN ENDS"
        );
    } else if (RadioInputMap_usesSecondaryGpio(input.function)) {
        if (reviewing) {
            snprintf(
                stepContext,
                sizeof(stepContext),
                "REVIEW  |  GPIO %d + %d",
                input.gpio,
                input.secondaryGpio
            );
        } else {
            snprintf(
                stepContext,
                sizeof(stepContext),
                "STEP %u/3  |  GPIO %d + %d",
                (unsigned)captureStep + 1U,
                input.gpio,
                input.secondaryGpio
            );
        }
    } else if (reviewing) {
        snprintf(
            stepContext,
            sizeof(stepContext),
            "REVIEW CAPTURES  |  GPIO %d",
            input.gpio
        );
    } else {
        snprintf(
            stepContext,
            sizeof(stepContext),
            "STEP %u/3  |  GPIO %d",
            (unsigned)captureStep + 1U,
            input.gpio
        );
    }
    snprintf(
        context,
        sizeof(context),
        "AFFECTS EVERY MODEL  |  %s",
        stepContext
    );
    const UiValueEditorActions actions = {
        "CANCEL",
        allCaptured() ? "SAVE" : "CAPTURE",
        "RESET"
    };
    UiManager_showValueEditor(
        validationError
            ? "CALIBRATION INVALID"
            : calibrationTitle(function),
        context,
        fields,
        3,
        captureStep,
        actions
    );
}

void InputCalibrationEditor_refreshLive() {
    if (allCaptured()) return;
    int live;
    if (readLive(live)) {
        UiManager_updateValueEditorField(captureStep, "LIVE SIGNAL");
        UiManager_updateValueEditorMeter(captureStep, signalMeter(live));
    }
}

void InputCalibrationEditor_handleInput(
    bool up,
    bool down,
    bool right,
    bool mid
) {
    (void)up;
    (void)down;
    (void)right;
    if (mid) {
        captureOrSave();
    }
}

void InputCalibrationEditor_handleTouch(int actionOrFieldIndex) {
    if (actionOrFieldIndex >= 0 && actionOrFieldIndex < 3) {
        // Capture order is fixed.
        draw();
    } else if (actionOrFieldIndex == UI_VALUE_ACTION_DECREMENT) {
        leave();
    } else if (actionOrFieldIndex == UI_VALUE_ACTION_SAVE) {
        captureOrSave();
    } else if (actionOrFieldIndex == UI_VALUE_ACTION_INCREMENT) {
        captured[0] = captured[1] = captured[2] = false;
        captureStep = 0;
        validationError = false;
        draw();
    }
}

void InputCalibrationEditor_handleFocus(int fieldIndex) {
    (void)fieldIndex;
}

bool InputCalibrationEditor_handleBack() {
    leave();
    return true;
}

bool InputCalibrationEditor_takeFinished() {
    const bool result = finished;
    finished = false;
    return result;
}
