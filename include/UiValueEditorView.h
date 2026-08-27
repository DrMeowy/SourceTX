#ifndef UI_VALUE_EDITOR_VIEW_H
#define UI_VALUE_EDITOR_VIEW_H

#include <lvgl.h>

static constexpr int UI_VALUE_ACTION_DECREMENT = 100;
static constexpr int UI_VALUE_ACTION_SAVE = 101;
static constexpr int UI_VALUE_ACTION_INCREMENT = 102;

struct UiValueEditorField {
    const char *label;
    const char *value;
    int meterValue;
    bool showMeter;
};

struct UiValueEditorActions {
    const char *left;
    const char *center;
    const char *right;
};

typedef void (*UiValueEditorView_ActivateFn)(int actionOrFieldIndex);
typedef void (*UiValueEditorView_FocusFn)(int fieldIndex);

void UiValueEditorView_begin(lv_obj_t *parent);
void UiValueEditorView_setActivateCallback(UiValueEditorView_ActivateFn callback);
void UiValueEditorView_setFocusCallback(UiValueEditorView_FocusFn callback);
void UiValueEditorView_show(
    const char *title,
    const char *context,
    const UiValueEditorField fields[],
    int fieldCount,
    int selectedField,
    const UiValueEditorActions &actions
);
// Lightweight live-data path. It updates only one visible value label and
// leaves the screen hierarchy and touch state unchanged.
void UiValueEditorView_updateFieldValue(int fieldIndex, const char *value);
void UiValueEditorView_updateFieldMeter(int fieldIndex, int meterValue);
void UiValueEditorView_updateContext(const char *context);
void UiValueEditorView_hide();
void UiValueEditorView_release();

#endif
