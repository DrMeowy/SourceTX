#ifndef UI_MODEL_GARAGE_VIEW_H
#define UI_MODEL_GARAGE_VIEW_H

#include <lvgl.h>

#include "Types.h"

typedef void (*UiModelGarageView_ActivateFn)(int modelIndex);
typedef void (*UiModelGarageView_FocusFn)(int modelIndex);

void UiModelGarageView_begin(lv_obj_t *parent);
void UiModelGarageView_setActivateCallback(UiModelGarageView_ActivateFn callback);
void UiModelGarageView_setFocusCallback(UiModelGarageView_FocusFn callback);
void UiModelGarageView_show(
    const char *const labels[],
    int modelCount,
    int selectedIndex,
    int activeIndex,
    const char *description,
    ModelImageId imageId,
    const char *status
);
void UiModelGarageView_hide();
void UiModelGarageView_release();

#endif
