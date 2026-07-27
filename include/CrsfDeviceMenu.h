#ifndef CRSF_DEVICE_MENU_H
#define CRSF_DEVICE_MENU_H

#include "Types.h"

typedef void (*CrsfDeviceMenu_NavigateFn)(UiScreen destination);
typedef void (*CrsfDeviceMenu_RedrawFn)();

void CrsfDeviceMenu_begin(
    CrsfDeviceMenu_NavigateFn navigate,
    CrsfDeviceMenu_RedrawFn redraw
);

void CrsfDeviceMenu_open();
bool CrsfDeviceMenu_ownsScreen(UiScreen screen);
void CrsfDeviceMenu_render(UiScreen screen);
void CrsfDeviceMenu_handleBack(UiScreen screen);
void CrsfDeviceMenu_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);
void CrsfDeviceMenu_handleTouch(UiScreen screen, int itemOrAction);
void CrsfDeviceMenu_handleFocus(UiScreen screen, int itemIndex);
void CrsfDeviceMenu_update(UiScreen screen);

#endif
