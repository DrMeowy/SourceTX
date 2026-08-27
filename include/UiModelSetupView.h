#ifndef UI_MODEL_SETUP_VIEW_H
#define UI_MODEL_SETUP_VIEW_H

#include <lvgl.h>

#include "Types.h"

typedef void (*UiModelSetupView_ActivateFn)(int actionIndex);
typedef void (*UiModelSetupView_FocusFn)(int actionIndex);

void UiModelSetupView_begin(lv_obj_t *parent);
void UiModelSetupView_setActivateCallback(
    UiModelSetupView_ActivateFn callback
);
void UiModelSetupView_setFocusCallback(UiModelSetupView_FocusFn callback);
void UiModelSetupView_show(
    uint8_t modelIndex,
    const char *modelName,
    const char *description,
    ModelImageId imageId,
    bool active,
    int selectedAction
);
void UiModelSetupView_showTemplates(
    uint8_t modelIndex,
    const char *modelName,
    const char *description,
    ModelImageId imageId,
    bool active,
    const char *const templateNames[],
    int templateCount,
    int selectedTemplate
);
void UiModelSetupView_hide();
void UiModelSetupView_release();

#endif
