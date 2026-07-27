#ifndef DATE_TIME_EDITOR_H
#define DATE_TIME_EDITOR_H

#include "Types.h"

typedef void (*DateTimeEditor_NavigateFn)(UiScreen destination);
typedef void (*DateTimeEditor_RedrawFn)();

void DateTimeEditor_begin(
    DateTimeEditor_NavigateFn navigate,
    DateTimeEditor_RedrawFn redraw
);
bool DateTimeEditor_openFromTransmitterList(int itemIndex);
void DateTimeEditor_openQuick();
bool DateTimeEditor_ownsScreen(UiScreen screen);
void DateTimeEditor_render(UiScreen screen);
void DateTimeEditor_handleBack(UiScreen screen);
void DateTimeEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);
void DateTimeEditor_handleTouch(UiScreen screen, int itemOrAction);
void DateTimeEditor_handleFocus(UiScreen screen, int itemIndex);

#endif
