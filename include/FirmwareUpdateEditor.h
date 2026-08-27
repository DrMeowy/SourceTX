#ifndef FIRMWARE_UPDATE_EDITOR_H
#define FIRMWARE_UPDATE_EDITOR_H

#include "Types.h"

typedef void (*FirmwareUpdateEditor_NavigateFn)(UiScreen destination);
typedef void (*FirmwareUpdateEditor_RedrawFn)();

void FirmwareUpdateEditor_begin(
    FirmwareUpdateEditor_NavigateFn navigate,
    FirmwareUpdateEditor_RedrawFn redraw
);
void FirmwareUpdateEditor_openFromAbout();
void FirmwareUpdateEditor_openFromSettings(UiScreen returnDestination);
bool FirmwareUpdateEditor_ownsScreen(UiScreen screen);
void FirmwareUpdateEditor_render(UiScreen screen);
void FirmwareUpdateEditor_handleBack(UiScreen screen);
void FirmwareUpdateEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);
void FirmwareUpdateEditor_handleTouch(UiScreen screen, int itemOrAction);
void FirmwareUpdateEditor_handleFocus(UiScreen screen, int itemIndex);
void FirmwareUpdateEditor_update(UiScreen screen);

#endif
