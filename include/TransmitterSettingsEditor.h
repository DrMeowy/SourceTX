#ifndef TRANSMITTER_SETTINGS_EDITOR_H
#define TRANSMITTER_SETTINGS_EDITOR_H

#include "Types.h"

typedef void (*TransmitterSettingsEditor_NavigateFn)(UiScreen destination);
typedef void (*TransmitterSettingsEditor_RedrawFn)();

void TransmitterSettingsEditor_begin(
    TransmitterSettingsEditor_NavigateFn navigate,
    TransmitterSettingsEditor_RedrawFn redraw
);
bool TransmitterSettingsEditor_ownsScreen(UiScreen screen);
bool TransmitterSettingsEditor_openFromList(int itemIndex);
void TransmitterSettingsEditor_openFactoryResetFromSettings();
int TransmitterSettingsEditor_lastListIndex();
void TransmitterSettingsEditor_render(UiScreen screen);
void TransmitterSettingsEditor_handleBack(UiScreen screen);
void TransmitterSettingsEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);
void TransmitterSettingsEditor_handleTouch(UiScreen screen, int itemOrAction);
void TransmitterSettingsEditor_handleFocus(UiScreen screen, int itemIndex);

#endif
