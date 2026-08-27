#ifndef BASIC_SETTINGS_EDITOR_H
#define BASIC_SETTINGS_EDITOR_H

#include <Arduino.h>
#include "Types.h"

// Basic Settings editor for channel setup, dead-zone tuning, and the associated edit/commit flow.
// MenuManager owns navigation outside these screens and delegates rendering and input here.

enum BasicEditKind {
    BASIC_EDIT_NONE = 0,
    BASIC_EDIT_REVERSE,
    BASIC_EDIT_ENDPOINTS,
    BASIC_EDIT_TRIM,
    BASIC_EDIT_EXPO
};

enum BasicSettingsEditor_BackResult {
    BASIC_SETTINGS_BACK_STAYED_IN_EDITOR,  // editor -> channel pick
    BASIC_SETTINGS_BACK_TO_BASIC_LIST      // channel pick -> Basic Settings list
};

typedef void (*BasicSettingsEditor_SetScreenFn)(UiScreen screen);
typedef void (*BasicSettingsEditor_RedrawFn)();

void BasicSettingsEditor_begin(
    BasicSettingsEditor_SetScreenFn setScreenFn,
    BasicSettingsEditor_RedrawFn redrawFn
);

// Keep the editor's target model synchronized with MenuManager.
void BasicSettingsEditor_setActiveModelIndex(uint8_t index);

bool BasicSettingsEditor_ownsScreen(UiScreen screen);

void BasicSettingsEditor_render(UiScreen currentScreen);
// Refresh live values without rebuilding the editor view.
void BasicSettingsEditor_refreshInputCalibrationLive(UiScreen currentScreen);
void BasicSettingsEditor_refreshChannelOutputLive(UiScreen currentScreen);

// Enter the selected Basic Settings item (indices 0..5).
void BasicSettingsEditor_handleEnterFromBasicList(int selectedIndex);

void BasicSettingsEditor_handleInput(
    UiScreen currentScreen,
    bool up,
    bool down,
    bool left,
    bool right,
    bool mid
);

void BasicSettingsEditor_handleTouch(UiScreen currentScreen, int actionOrFieldIndex);
void BasicSettingsEditor_handleFocus(UiScreen currentScreen, int fieldIndex);

// Leave the current editor and report the destination state.
BasicSettingsEditor_BackResult BasicSettingsEditor_handleBack(UiScreen currentScreen);

#endif
