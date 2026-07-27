#ifndef UI_MODEL_IMAGE_PICKER_VIEW_H
#define UI_MODEL_IMAGE_PICKER_VIEW_H

#include <lvgl.h>

#include "Types.h"

typedef void (*UiModelImagePickerView_ActivateFn)(int imageIndex);
typedef void (*UiModelImagePickerView_FocusFn)(int imageIndex);

void UiModelImagePickerView_begin(lv_obj_t *parent);
void UiModelImagePickerView_setActivateCallback(
    UiModelImagePickerView_ActivateFn callback
);
void UiModelImagePickerView_setFocusCallback(
    UiModelImagePickerView_FocusFn callback
);
void UiModelImagePickerView_show(ModelImageId selected);
void UiModelImagePickerView_hide();

#endif
