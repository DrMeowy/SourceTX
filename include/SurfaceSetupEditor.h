#ifndef SURFACE_SETUP_EDITOR_H
#define SURFACE_SETUP_EDITOR_H

#include "Types.h"

typedef void (*SurfaceSetupEditor_NavigateFn)(UiScreen destination);
typedef void (*SurfaceSetupEditor_RedrawFn)();

void SurfaceSetupEditor_begin(
    uint8_t modelIndex,
    SurfaceSetupEditor_NavigateFn navigate,
    SurfaceSetupEditor_RedrawFn redraw
);
void SurfaceSetupEditor_setActiveModelIndex(uint8_t index);
bool SurfaceSetupEditor_ownsScreen(UiScreen screen);
bool SurfaceSetupEditor_openFromAdvancedList(int itemIndex);
int SurfaceSetupEditor_lastAdvancedIndex();
void SurfaceSetupEditor_render(UiScreen screen);
void SurfaceSetupEditor_handleBack(UiScreen screen);
void SurfaceSetupEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);
void SurfaceSetupEditor_handleTouch(UiScreen screen, int itemOrAction);
void SurfaceSetupEditor_handleFocus(UiScreen screen, int itemIndex);

#endif
