#ifndef UI_ABOUT_VIEW_H
#define UI_ABOUT_VIEW_H

#include <lvgl.h>

typedef void (*UiAboutView_ActivateFn)(int action);
typedef void (*UiAboutView_FocusFn)(int action);

constexpr int UI_ABOUT_ACTION_DEVELOPER_TAP = 100;

void UiAboutView_begin(lv_obj_t *parent);
void UiAboutView_setActivateCallback(UiAboutView_ActivateFn callback);
void UiAboutView_setFocusCallback(UiAboutView_FocusFn callback);
void UiAboutView_show(int selectedAction);
void UiAboutView_hide();
void UiAboutView_release();

#endif
