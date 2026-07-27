#ifndef RECEIVER_FAILSAFE_SYNC_H
#define RECEIVER_FAILSAFE_SYNC_H

#include "Types.h"

typedef void (*ReceiverFailsafeSync_NavigateFn)(UiScreen destination);
typedef void (*ReceiverFailsafeSync_RedrawFn)();

void ReceiverFailsafeSync_begin(
    ReceiverFailsafeSync_NavigateFn navigate,
    ReceiverFailsafeSync_RedrawFn redraw
);
void ReceiverFailsafeSync_open();
bool ReceiverFailsafeSync_ownsScreen(UiScreen screen);
void ReceiverFailsafeSync_render();
void ReceiverFailsafeSync_update(UiScreen currentScreen);
void ReceiverFailsafeSync_handleBack();
void ReceiverFailsafeSync_handleInput(bool left, bool right, bool mid);
void ReceiverFailsafeSync_handleTouch(int itemOrAction);

#endif
