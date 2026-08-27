#ifndef INPUT_CALIBRATION_EDITOR_H
#define INPUT_CALIBRATION_EDITOR_H

#include "Types.h"

typedef void (*InputCalibrationEditor_SetScreenFn)(UiScreen screen);
typedef void (*InputCalibrationEditor_RedrawFn)();

void InputCalibrationEditor_begin(
    InputCalibrationEditor_SetScreenFn setScreenFn,
    InputCalibrationEditor_RedrawFn redrawFn
);
bool InputCalibrationEditor_open(uint8_t inputSlot);
bool InputCalibrationEditor_ownsScreen(UiScreen screen);
void InputCalibrationEditor_render();
void InputCalibrationEditor_refreshLive();
void InputCalibrationEditor_handleInput(
    bool up,
    bool down,
    bool right,
    bool mid
);
void InputCalibrationEditor_handleTouch(int actionOrFieldIndex);
void InputCalibrationEditor_handleFocus(int fieldIndex);
bool InputCalibrationEditor_handleBack();
bool InputCalibrationEditor_takeFinished();

#endif
