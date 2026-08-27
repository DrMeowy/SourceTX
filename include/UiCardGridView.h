#ifndef UI_CARD_GRID_VIEW_H
#define UI_CARD_GRID_VIEW_H

#include <lvgl.h>

typedef void (*UiCardGridView_ActivateFn)(int itemIndex);
typedef void (*UiCardGridView_FocusFn)(int itemIndex);

void UiCardGridView_begin(lv_obj_t *parent);
void UiCardGridView_setActivateCallback(UiCardGridView_ActivateFn callback);
void UiCardGridView_setFocusCallback(UiCardGridView_FocusFn callback);
void UiCardGridView_show(
    const char *title,
    const char *const items[],
    int itemCount,
    int selectedIndex
);
void UiCardGridView_hide();
void UiCardGridView_release();

#endif
