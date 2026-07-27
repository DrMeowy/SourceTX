#ifndef UI_INPUT_MONITOR_VIEW_H
#define UI_INPUT_MONITOR_VIEW_H

#include <lvgl.h>

#include "ControlRouter.h"

void UiInputMonitorView_begin(lv_obj_t *parent);
void UiInputMonitorView_show();
void UiInputMonitorView_hide();
bool UiInputMonitorView_isVisible();
void UiInputMonitorView_update(const ControlRouteSnapshot &snapshot);

#endif
