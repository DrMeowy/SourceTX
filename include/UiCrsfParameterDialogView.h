#ifndef UI_CRSF_PARAMETER_DIALOG_VIEW_H
#define UI_CRSF_PARAMETER_DIALOG_VIEW_H

#include <lvgl.h>
#include <stdint.h>

static constexpr int UI_CRSF_DIALOG_ACTION_CLOSE = 22000;
static constexpr int UI_CRSF_DIALOG_ACTION_PARAMETER_BASE = 22100;
static constexpr int UI_CRSF_DIALOG_MAX_ROWS = 12;

struct UiCrsfParameterDialogRow {
    uint8_t parameterId = 0;
    const char *name = nullptr;
    const char *value = nullptr;
    const char *options = nullptr;
    int selectedOption = 0;
    int optionActionBase = 0;
    bool danger = false;
};

typedef void (*UiCrsfParameterDialogView_ActivateFn)(int action);

void UiCrsfParameterDialogView_begin(lv_obj_t *parent);
void UiCrsfParameterDialogView_setActivateCallback(
    UiCrsfParameterDialogView_ActivateFn callback
);
void UiCrsfParameterDialogView_showFolder(
    const char *title,
    const UiCrsfParameterDialogRow rows[],
    int rowCount,
    int selectedRow
);
void UiCrsfParameterDialogView_showValue(
    const char *title,
    const char *context,
    const char *value,
    bool editable
);
void UiCrsfParameterDialogView_hide();
void UiCrsfParameterDialogView_release();
bool UiCrsfParameterDialogView_isVisible();

#endif
