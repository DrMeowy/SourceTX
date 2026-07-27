#ifndef MODEL_MENU_H
#define MODEL_MENU_H

#include "Types.h"

typedef void (*ModelMenu_NavigateFn)(UiScreen destination);
typedef void (*ModelMenu_ActiveChangedFn)(uint8_t modelIndex);
typedef void (*ModelMenu_RedrawFn)();

void ModelMenu_begin(
    uint8_t activeModelIndex,
    ModelMenu_NavigateFn navigate,
    ModelMenu_ActiveChangedFn activeChanged,
    ModelMenu_RedrawFn redraw
);

void ModelMenu_open();
void ModelMenu_returnFromSettings();
bool ModelMenu_ownsScreen(UiScreen screen);
void ModelMenu_render(UiScreen screen);
void ModelMenu_handleBack(UiScreen screen);
void ModelMenu_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);
void ModelMenu_handleTouch(UiScreen screen, int itemIndex);
void ModelMenu_handleFocus(UiScreen screen, int itemIndex);

#endif
