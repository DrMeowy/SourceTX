#ifndef TELEMETRY_MENU_H
#define TELEMETRY_MENU_H

#include "Types.h"

typedef void (*TelemetryMenu_NavigateFn)(UiScreen destination);
typedef void (*TelemetryMenu_RedrawFn)();

void TelemetryMenu_begin(
    TelemetryMenu_NavigateFn navigate,
    TelemetryMenu_RedrawFn redraw
);
void TelemetryMenu_open();
bool TelemetryMenu_ownsScreen(UiScreen screen);
void TelemetryMenu_render(UiScreen screen);
void TelemetryMenu_handleBack(UiScreen screen);
void TelemetryMenu_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);
void TelemetryMenu_handleTouch(UiScreen screen, int itemOrAction);
void TelemetryMenu_handleFocus(UiScreen screen, int itemIndex);

#endif
