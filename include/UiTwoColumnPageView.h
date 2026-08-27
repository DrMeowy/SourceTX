#ifndef UI_TWO_COLUMN_PAGE_VIEW_H
#define UI_TWO_COLUMN_PAGE_VIEW_H

#include <lvgl.h>

void UiTwoColumnPageView_begin(lv_obj_t *parent);
void UiTwoColumnPageView_show(
    const char *leftTitle,
    const char *leftText,
    const char *rightTitle,
    const char *rightText
);
void UiTwoColumnPageView_hide();
bool UiTwoColumnPageView_isVisible();
void UiTwoColumnPageView_release();

#endif
