#ifndef UI_DASHBOARD_TOUCH_VIEW_H
#define UI_DASHBOARD_TOUCH_VIEW_H

#include <lvgl.h>

typedef void (*UiDashboardTouchView_SwipeFn)();

void UiDashboardTouchView_begin(lv_obj_t *parent, int width, int height);
void UiDashboardTouchView_setSwipeCallback(
    UiDashboardTouchView_SwipeFn callback
);
void UiDashboardTouchView_show();
void UiDashboardTouchView_hide();
bool UiDashboardTouchView_isVisible();
void UiDashboardTouchView_reload();
void UiDashboardTouchView_release();

#endif
