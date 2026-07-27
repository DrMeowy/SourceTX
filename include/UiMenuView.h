#ifndef UI_MENU_VIEW_H
#define UI_MENU_VIEW_H

#include <lvgl.h>

typedef void (*UiMenuView_ActivateFn)(int itemIndex);
typedef void (*UiMenuView_FocusFn)(int itemIndex);

void UiMenuView_begin(lv_obj_t *parent);
void UiMenuView_setActivateCallback(UiMenuView_ActivateFn callback);
void UiMenuView_setFocusCallback(UiMenuView_FocusFn callback);
void UiMenuView_show(
    const char *title,
    const char *subtitle,
    const char *const items[],
    int itemCount,
    int selectedIndex,
    const char *footer
);
void UiMenuView_hide();

#endif
