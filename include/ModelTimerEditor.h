#ifndef MODEL_TIMER_EDITOR_H
#define MODEL_TIMER_EDITOR_H

#include "Types.h"

typedef void (*ModelTimerEditor_NavigateFn)(UiScreen destination);
typedef void (*ModelTimerEditor_RedrawFn)();

void ModelTimerEditor_begin(
    uint8_t activeModelIndex,
    ModelTimerEditor_NavigateFn navigate,
    ModelTimerEditor_RedrawFn redraw
);
void ModelTimerEditor_setActiveModelIndex(uint8_t index);
bool ModelTimerEditor_openFromTransmitterList(int itemIndex);
bool ModelTimerEditor_ownsScreen(UiScreen screen);
void ModelTimerEditor_render(UiScreen screen);
void ModelTimerEditor_handleBack(UiScreen screen);
void ModelTimerEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);
void ModelTimerEditor_handleTouch(UiScreen screen, int itemOrAction);
void ModelTimerEditor_handleFocus(UiScreen screen, int itemIndex);

#endif
