#ifndef UI_CHANNEL_MONITOR_VIEW_H
#define UI_CHANNEL_MONITOR_VIEW_H

#include <lvgl.h>
#include <stdint.h>

#include "Types.h"

void UiChannelMonitorView_begin(lv_obj_t *parent);
void UiChannelMonitorView_show(uint8_t bank);
void UiChannelMonitorView_hide();
bool UiChannelMonitorView_isVisible();
void UiChannelMonitorView_update(
    const ModelConfig &model,
    const uint16_t channels[],
    int channelCount
);

#endif
