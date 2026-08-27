#ifndef UI_NOTIFICATION_VIEW_H
#define UI_NOTIFICATION_VIEW_H

#include <lvgl.h>

#include "AlertCenter.h"

static constexpr int UI_NOTIFICATION_ACTION_OK = 500;
typedef void (*UiNotificationView_ActivateFn)(int action);

void UiNotificationView_begin(lv_obj_t *parent);
void UiNotificationView_setActivateCallback(
    UiNotificationView_ActivateFn callback
);
void UiNotificationView_update(const AlertSnapshot &alert);
bool UiNotificationView_isVisible();
void UiNotificationView_release();

#endif
