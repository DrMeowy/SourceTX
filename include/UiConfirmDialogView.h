#ifndef UI_CONFIRM_DIALOG_VIEW_H
#define UI_CONFIRM_DIALOG_VIEW_H

#include <lvgl.h>

typedef void (*UiConfirmDialogView_ActivateFn)(int action);

struct UiConfirmDialogAction {
    const char *label = nullptr;
    int action = -1;
    bool success = false;
    bool danger = false;
};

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
void UiConfirmDialogView_showChoices(
    const char *title,
    const char *message,
    const char *confirmText,
    const char *cancelText,
    bool confirmSuccess,
    bool confirmDanger,
    bool cancelDanger
);
void UiConfirmDialogView_showActionList(
    const char *title,
    const char *message,
    const UiConfirmDialogAction actions[],
    uint8_t actionCount,
    uint8_t selectedAction
);
// progressPercent < 0 hides the progress bar.
void UiConfirmDialogView_showStatus(
    const char *title,
    const char *message,
    int progressPercent
);
void UiConfirmDialogView_hide();
bool UiConfirmDialogView_isVisible();
void UiConfirmDialogView_release();

#endif
