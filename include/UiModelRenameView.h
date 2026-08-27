#ifndef UI_MODEL_RENAME_VIEW_H
#define UI_MODEL_RENAME_VIEW_H

#include <lvgl.h>

static constexpr int UI_MODEL_RENAME_BACKSPACE = 800;
static constexpr int UI_MODEL_RENAME_CLEAR = 801;
static constexpr int UI_MODEL_RENAME_CURSOR_LEFT = 802;
static constexpr int UI_MODEL_RENAME_CURSOR_RIGHT = 803;
static constexpr int UI_MODEL_RENAME_TOGGLE_PASSWORD = 804;

typedef void (*UiModelRenameView_ActivateFn)(int keyOrAction);

void UiModelRenameView_begin(lv_obj_t *parent);
void UiModelRenameView_setActivateCallback(
    UiModelRenameView_ActivateFn callback
);
void UiModelRenameView_show(
    uint8_t modelIndex,
    const char *fieldName,
    const char *name,
    uint8_t cursor,
    uint8_t maximumLength,
    bool selectAll
);
void UiModelRenameView_showText(
    const char *context,
    const char *fieldName,
    const char *text,
    uint8_t cursor,
    uint8_t maximumLength,
    bool passwordMode,
    bool revealPassword = false,
    bool selectAll = false
);
void UiModelRenameView_hide();
void UiModelRenameView_release();

#endif
