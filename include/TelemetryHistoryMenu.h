#ifndef TELEMETRY_HISTORY_MENU_H
#define TELEMETRY_HISTORY_MENU_H

#include "Types.h"

typedef void (*TelemetryHistoryMenu_NavigateFn)(UiScreen destination);
typedef void (*TelemetryHistoryMenu_RedrawFn)();

void TelemetryHistoryMenu_begin(
    TelemetryHistoryMenu_NavigateFn navigate,
    TelemetryHistoryMenu_RedrawFn redraw
);
void TelemetryHistoryMenu_open(UiScreen returnDestination);
bool TelemetryHistoryMenu_ownsScreen(UiScreen screen);
void TelemetryHistoryMenu_render();
void TelemetryHistoryMenu_handleBack();
void TelemetryHistoryMenu_handleInput(
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);
void TelemetryHistoryMenu_handleTouch(int itemOrAction);
void TelemetryHistoryMenu_handleFocus(int itemIndex);

#endif
