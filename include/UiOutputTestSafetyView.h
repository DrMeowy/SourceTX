#ifndef UI_OUTPUT_TEST_SAFETY_VIEW_H
#define UI_OUTPUT_TEST_SAFETY_VIEW_H

#include <lvgl.h>

#include "OutputTestSafety.h"

static constexpr int UI_OUTPUT_SAFETY_ACTION_RUN_CHECK = 200;

typedef void (*UiOutputTestSafetyView_ActivateFn)(int action);

void UiOutputTestSafetyView_begin(lv_obj_t *parent);
void UiOutputTestSafetyView_setActivateCallback(
    UiOutputTestSafetyView_ActivateFn callback
);
void UiOutputTestSafetyView_show();
void UiOutputTestSafetyView_hide();
void UiOutputTestSafetyView_release();
bool UiOutputTestSafetyView_isVisible();
bool UiOutputTestSafetyView_isActionHeld();
void UiOutputTestSafetyView_update(
    const OutputTestSafetySnapshot &snapshot,
    int throttlePercent,
    bool throttleMapped
);

#endif
