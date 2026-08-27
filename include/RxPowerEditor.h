#ifndef RX_POWER_EDITOR_H
#define RX_POWER_EDITOR_H

#include "Types.h"

typedef void (*RxPowerEditor_NavigateFn)(UiScreen destination);
typedef void (*RxPowerEditor_RedrawFn)();

void RxPowerEditor_begin(
    RxPowerEditor_NavigateFn navigate,
    RxPowerEditor_RedrawFn redraw
);
void RxPowerEditor_open();
void RxPowerEditor_openRx();
void RxPowerEditor_openRxFrom(UiScreen returnDestination);
void RxPowerEditor_openTx();
void RxPowerEditor_openTxFrom(UiScreen returnDestination);
bool RxPowerEditor_ownsScreen(UiScreen screen);
void RxPowerEditor_render(UiScreen screen);
void RxPowerEditor_handleBack(UiScreen screen);
void RxPowerEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);
void RxPowerEditor_handleTouch(UiScreen screen, int itemOrAction);
void RxPowerEditor_handleFocus(UiScreen screen, int itemIndex);
void RxPowerEditor_update(UiScreen screen);

#endif
