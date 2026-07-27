#ifndef SYSTEM_SETTINGS_EDITOR_H
#define SYSTEM_SETTINGS_EDITOR_H

#include "Types.h"

typedef void (*SystemSettingsEditor_NavigateFn)(UiScreen destination);
typedef void (*SystemSettingsEditor_RedrawFn)();

void SystemSettingsEditor_begin(
    SystemSettingsEditor_NavigateFn navigate,
    SystemSettingsEditor_RedrawFn redraw
);
bool SystemSettingsEditor_ownsScreen(UiScreen screen);
bool SystemSettingsEditor_openFromList(int itemIndex);
void SystemSettingsEditor_openUpdateFromAbout();
int SystemSettingsEditor_lastListIndex();
void SystemSettingsEditor_render(UiScreen screen);
void SystemSettingsEditor_handleBack(UiScreen screen);
void SystemSettingsEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);
void SystemSettingsEditor_handleTouch(UiScreen screen, int itemOrAction);
void SystemSettingsEditor_handleFocus(UiScreen screen, int itemIndex);

#endif
