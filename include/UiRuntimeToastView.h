#ifndef UI_RUNTIME_TOAST_VIEW_H
#define UI_RUNTIME_TOAST_VIEW_H

#include <lvgl.h>

void UiRuntimeToastView_begin(lv_obj_t *parent);
void UiRuntimeToastView_show(const char *title, const char *detail);
void UiRuntimeToastView_update();
void UiRuntimeToastView_hide();
void UiRuntimeToastView_release();

#endif
