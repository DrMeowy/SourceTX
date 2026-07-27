#ifndef UI_CONFIRM_DIALOG_VIEW_H
#define UI_CONFIRM_DIALOG_VIEW_H

#include <lvgl.h>

typedef void (*UiConfirmDialogView_ActivateFn)(int action);

void UiConfirmDialogView_begin(lv_obj_t *parent);
void UiConfirmDialogView_setActivateCallback(
    UiConfirmDialogView_ActivateFn callback
);
void UiConfirmDialogView_show(
    const char *title,
    const char *message,
    const char *confirmText,
    bool showCancel,
    bool danger
);
void UiConfirmDialogView_hide();
bool UiConfirmDialogView_isVisible();

#endif
