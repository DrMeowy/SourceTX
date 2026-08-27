#ifndef TELEMETRY_SETTINGS_EDITOR_H
#define TELEMETRY_SETTINGS_EDITOR_H

#include "Types.h"

typedef void (*TelemetrySettingsEditor_NavigateFn)(UiScreen destination);
typedef void (*TelemetrySettingsEditor_RedrawFn)();

void TelemetrySettingsEditor_begin(
    TelemetrySettingsEditor_NavigateFn navigate,
    TelemetrySettingsEditor_RedrawFn redraw);
bool TelemetrySettingsEditor_openFromTransmitterList(int itemIndex);
int TelemetrySettingsEditor_lastListIndex();
bool TelemetrySettingsEditor_ownsScreen(UiScreen screen);
void TelemetrySettingsEditor_render(UiScreen screen);
void TelemetrySettingsEditor_handleBack(UiScreen screen);
void TelemetrySettingsEditor_handleInput(
    UiScreen screen, bool left, bool right, bool up, bool down, bool mid);
void TelemetrySettingsEditor_handleTouch(UiScreen screen, int action);
void TelemetrySettingsEditor_handleFocus(UiScreen screen, int itemIndex);

#endif
