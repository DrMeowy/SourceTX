#ifndef DASHBOARD_SETTINGS_EDITOR_H
#define DASHBOARD_SETTINGS_EDITOR_H

#include <stdint.h>

#include "Types.h"

typedef void (*DashboardSettingsEditor_NavigateFn)(UiScreen destination);
typedef void (*DashboardSettingsEditor_RedrawFn)();

void DashboardSettingsEditor_begin(
    uint8_t activeModelIndex,
    DashboardSettingsEditor_NavigateFn navigate,
    DashboardSettingsEditor_RedrawFn redraw
);
void DashboardSettingsEditor_setActiveModelIndex(uint8_t modelIndex);
void DashboardSettingsEditor_open();
bool DashboardSettingsEditor_ownsScreen(UiScreen screen);
void DashboardSettingsEditor_render(UiScreen screen);
void DashboardSettingsEditor_handleBack(UiScreen screen);
void DashboardSettingsEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);
void DashboardSettingsEditor_handleTouch(UiScreen screen, int itemOrAction);
void DashboardSettingsEditor_handleFocus(UiScreen screen, int itemOrAction);

#endif
