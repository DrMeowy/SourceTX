#ifndef UI_CHANNEL_MONITOR_VIEW_H
#define UI_CHANNEL_MONITOR_VIEW_H

#include <lvgl.h>
#include <stdint.h>

void UiChannelMonitorView_begin(lv_obj_t *parent);
void UiChannelMonitorView_show(uint8_t bank);
void UiChannelMonitorView_hide();
void UiChannelMonitorView_release();
bool UiChannelMonitorView_isVisible();
void UiChannelMonitorView_update(
    const uint16_t channels[],
    int channelCount
);

#endif
