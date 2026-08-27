#ifndef UI_CHANNEL_EDITOR_VIEW_H
#define UI_CHANNEL_EDITOR_VIEW_H

#include <lvgl.h>

#include "Types.h"
#include "UiValueEditorView.h"

static constexpr int UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE = 720;
static constexpr int UI_CHANNEL_EDITOR_ACTION_TAB_BASE = 740;

typedef void (*UiChannelEditorView_ActivateFn)(int actionOrField);
typedef void (*UiChannelEditorView_FocusFn)(int actionOrField);

void UiChannelEditorView_begin(lv_obj_t *parent);
void UiChannelEditorView_setActivateCallback(
    UiChannelEditorView_ActivateFn callback
);
void UiChannelEditorView_setFocusCallback(
    UiChannelEditorView_FocusFn callback
);
void UiChannelEditorView_show(
    int channelIndex,
    bool channelFocused,
    const UiValueEditorField fields[],
    int fieldCount,
    int selectedField,
    const UiValueEditorActions &actions
);
void UiChannelEditorView_showTabbed(
    int channelIndex,
    bool channelFocused,
    const char *const tabs[],
    int tabCount,
    int selectedTab,
    const UiValueEditorField fields[],
    int fieldCount,
    int selectedField,
    const UiValueEditorActions &actions
);
void UiChannelEditorView_updateLive(int outputPercent);
void UiChannelEditorView_hide();
void UiChannelEditorView_release();

#endif
