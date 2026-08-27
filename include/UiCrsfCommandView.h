#ifndef UI_CRSF_COMMAND_VIEW_H
#define UI_CRSF_COMMAND_VIEW_H

#include <lvgl.h>

void UiCrsfCommandView_begin(lv_obj_t *parent);
void UiCrsfCommandView_show(
    const char *commandName,
    const char *stateText,
    const char *detailText,
    const char *actionText,
    uint8_t holdProgress,
    bool danger
);
void UiCrsfCommandView_hide();
void UiCrsfCommandView_release();
bool UiCrsfCommandView_isActionHeld();
bool UiCrsfCommandView_consumeCancelRequested();

#endif
