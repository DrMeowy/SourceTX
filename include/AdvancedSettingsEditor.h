#ifndef ADVANCED_SETTINGS_EDITOR_H
#define ADVANCED_SETTINGS_EDITOR_H

#include "Types.h"

typedef void (*AdvancedSettingsEditor_NavigateFn)(UiScreen destination);
typedef void (*AdvancedSettingsEditor_RedrawFn)();

void AdvancedSettingsEditor_begin(
    uint8_t activeModelIndex,
    AdvancedSettingsEditor_NavigateFn navigate,
    AdvancedSettingsEditor_RedrawFn redraw
);
void AdvancedSettingsEditor_setActiveModelIndex(uint8_t index);
bool AdvancedSettingsEditor_ownsScreen(UiScreen screen);
bool AdvancedSettingsEditor_openFromAdvancedList(int itemIndex);
int AdvancedSettingsEditor_lastAdvancedIndex();
void AdvancedSettingsEditor_render(UiScreen screen);
void AdvancedSettingsEditor_handleBack(UiScreen screen);
void AdvancedSettingsEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);
void AdvancedSettingsEditor_handleTouch(UiScreen screen, int itemOrAction);
void AdvancedSettingsEditor_handleFocus(UiScreen screen, int itemIndex);

#endif
