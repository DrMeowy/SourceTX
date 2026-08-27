#ifndef UI_CHANNEL_RAIL_H
#define UI_CHANNEL_RAIL_H

#include <lvgl.h>

#include "Config.h"

typedef void (*UiChannelRailActionFn)(int action);
typedef void (*UiChannelRailInteractionFn)();

struct UiChannelRail {
    lv_obj_t *viewport = nullptr;
    lv_obj_t *rows[CRSF_CHANNEL_COUNT] = {};
    lv_obj_t *labels[CRSF_CHANNEL_COUNT] = {};
    UiChannelRailActionFn activate = nullptr;
    UiChannelRailActionFn focus = nullptr;
    UiChannelRailInteractionFn interact = nullptr;
    int actionBase = 0;
    int selectedChannel = 0;
    bool focused = true;
    bool activateUnchanged = false;
    bool pressChanged = false;
    bool touchMoved = false;
    lv_point_t touchStart = {0, 0};
};

void UiChannelRail_begin(
    UiChannelRail &rail,
    lv_obj_t *parent,
    int x,
    int titleY,
    int viewportY,
    int width,
    int height,
    int actionBase,
    bool activateUnchanged,
    UiChannelRailActionFn activate,
    UiChannelRailActionFn focus = nullptr,
    UiChannelRailInteractionFn interact = nullptr
);
void UiChannelRail_setSelection(
    UiChannelRail &rail,
    int channel,
    bool focused
);
void UiChannelRail_resetScroll(UiChannelRail &rail);
void UiChannelRail_release(UiChannelRail &rail);

#endif
