#ifndef CRSF_COMMAND_MENU_H
#define CRSF_COMMAND_MENU_H

#include "Types.h"

typedef void (*CrsfCommandMenu_NavigateFn)(UiScreen destination);
typedef void (*CrsfCommandMenu_RedrawFn)();

void CrsfCommandMenu_begin(
    CrsfCommandMenu_NavigateFn navigate,
    CrsfCommandMenu_RedrawFn redraw
);
void CrsfCommandMenu_open(uint8_t parameterId);
void CrsfCommandMenu_render();
void CrsfCommandMenu_handleBack();
void CrsfCommandMenu_handleInput(bool left);
void CrsfCommandMenu_update();

#endif
