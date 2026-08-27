#ifndef UI_EXPO_EDITOR_VIEW_H
#define UI_EXPO_EDITOR_VIEW_H

#include <lvgl.h>

#include "Types.h"

static constexpr int UI_DR_EXPO_ACTION_RATE = 710;
static constexpr int UI_DR_EXPO_ACTION_EXPO = 711;
static constexpr int UI_DR_EXPO_ACTION_NEGATIVE = 712;
static constexpr int UI_DR_EXPO_ACTION_POSITIVE = 713;

typedef void (*UiExpoEditorView_ActivateFn)(int action);

void UiExpoEditorView_begin(lv_obj_t *parent);
void UiExpoEditorView_setActivateCallback(UiExpoEditorView_ActivateFn callback);
void UiExpoEditorView_show(
    const ModelConfig &model,
    int channelIndex,
    bool editingRate,
    bool positiveSide
);
void UiExpoEditorView_hide();
void UiExpoEditorView_release();

#endif
