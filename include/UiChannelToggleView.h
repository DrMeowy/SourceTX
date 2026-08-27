#ifndef UI_CHANNEL_TOGGLE_VIEW_H
#define UI_CHANNEL_TOGGLE_VIEW_H

#include <lvgl.h>

#include "Config.h"

typedef void (*UiChannelToggleView_ActivateFn)(int channelIndex);
typedef void (*UiChannelToggleView_FocusFn)(int channelIndex);

void UiChannelToggleView_begin(lv_obj_t *parent);
void UiChannelToggleView_setActivateCallback(
    UiChannelToggleView_ActivateFn callback
);
void UiChannelToggleView_setFocusCallback(UiChannelToggleView_FocusFn callback);
void UiChannelToggleView_show(
    const char *const labels[],
    const bool values[],
    int selectedChannel
);
void UiChannelToggleView_hide();
void UiChannelToggleView_release();

#endif
