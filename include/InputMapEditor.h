#ifndef INPUT_MAP_EDITOR_H
#define INPUT_MAP_EDITOR_H

#include "Types.h"

typedef void (*InputMapEditor_SetScreenFn)(UiScreen screen);
typedef void (*InputMapEditor_RedrawFn)();

void InputMapEditor_begin(
    InputMapEditor_SetScreenFn setScreenFn,
    InputMapEditor_RedrawFn redrawFn
);
bool InputMapEditor_ownsScreen(UiScreen screen);
void InputMapEditor_open();
void InputMapEditor_render(UiScreen screen);
void InputMapEditor_handleInput(
    UiScreen screen,
    bool up,
    bool down,
    bool right,
    bool mid
);
void InputMapEditor_handleTouch(UiScreen screen, int actionOrFieldIndex);
void InputMapEditor_handleFocus(UiScreen screen, int fieldIndex);
bool InputMapEditor_handleBack(UiScreen screen);
void InputMapEditor_refreshCalibrationLive(UiScreen screen);

#endif
