#ifndef UI_CURVE_EDITOR_VIEW_H
#define UI_CURVE_EDITOR_VIEW_H

#include <lvgl.h>

#include "Types.h"

typedef void (*UiCurveEditorView_ActivateFn)(int itemIndex);
typedef void (*UiCurveEditorView_FocusFn)(int itemIndex);

static constexpr int UI_CURVE_ACTION_DECREMENT = 200;
static constexpr int UI_CURVE_ACTION_INCREMENT = 201;
static constexpr int UI_CURVE_ACTION_LINEAR = 202;
static constexpr int UI_CURVE_ACTION_POINT_VALUE_BASE = 1000;
static constexpr int UI_CURVE_ACTION_POINT_VALUE_STRIDE = 201;

inline int UiCurveEditorView_pointValueAction(uint8_t point, int8_t value) {
    return UI_CURVE_ACTION_POINT_VALUE_BASE +
        point * UI_CURVE_ACTION_POINT_VALUE_STRIDE + value + 100;
}

inline bool UiCurveEditorView_isPointValueAction(int action) {
    return action >= UI_CURVE_ACTION_POINT_VALUE_BASE &&
        action < UI_CURVE_ACTION_POINT_VALUE_BASE +
            5 * UI_CURVE_ACTION_POINT_VALUE_STRIDE;
}

inline uint8_t UiCurveEditorView_actionPoint(int action) {
    return (uint8_t)(
        (action - UI_CURVE_ACTION_POINT_VALUE_BASE) /
        UI_CURVE_ACTION_POINT_VALUE_STRIDE
    );
}

inline int8_t UiCurveEditorView_actionValue(int action) {
    return (int8_t)(
        (action - UI_CURVE_ACTION_POINT_VALUE_BASE) %
            UI_CURVE_ACTION_POINT_VALUE_STRIDE - 100
    );
}

void UiCurveEditorView_begin(lv_obj_t *parent);
void UiCurveEditorView_setActivateCallback(UiCurveEditorView_ActivateFn callback);
void UiCurveEditorView_setFocusCallback(UiCurveEditorView_FocusFn callback);
void UiCurveEditorView_show(
    const ThrottleCurveConfig &curve,
    bool reverseCurve,
    int selectedIndex
);
void UiCurveEditorView_hide();
void UiCurveEditorView_release();

#endif
