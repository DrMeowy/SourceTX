#ifndef STATUS_INDICATOR_EDITOR_H
#define STATUS_INDICATOR_EDITOR_H

#include "Types.h"

static constexpr int UI_STATUS_TYPE_BASE = 24000;
static constexpr int UI_STATUS_PIN_0_BASE = 24100;
static constexpr int UI_STATUS_PIN_1_BASE = 24200;
static constexpr int UI_STATUS_PIN_2_BASE = 24300;
static constexpr int UI_STATUS_ACTIVE_BASE = 24400;
static constexpr int UI_STATUS_BRIGHTNESS_BASE = 24500;

typedef void (*StatusIndicatorEditor_RedrawFn)();

void StatusIndicatorEditor_begin(StatusIndicatorEditor_RedrawFn redraw);
void StatusIndicatorEditor_openEmbedded();
bool StatusIndicatorEditor_saveEmbedded();
int StatusIndicatorEditor_rowCount();
void StatusIndicatorEditor_render();
void StatusIndicatorEditor_handleTouch(int itemIndex);
void StatusIndicatorEditor_handleEmbeddedInput(
    bool up,
    bool down,
    bool mid
);
void StatusIndicatorEditor_handleFocus(int itemIndex);

#endif
