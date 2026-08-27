#include "UiCurveEditorView.h"

#include <stdint.h>
#include <stdio.h>

#include "DisplayConfig.h"
#include "ThrottleCurveUtils.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_14);
LV_FONT_DECLARE(lv_font_montserrat_20);

namespace {

constexpr int ITEM_COUNT = 7;
constexpr int GRAPH_X = 8;
constexpr int GRAPH_Y = 32;
constexpr int ROW_HEIGHT = 26;
constexpr int ROW_GAP = 3;
int graphWidth() { return DisplayConfig_isPortrait() ? 304 : 292; }
int graphHeight() { return DisplayConfig_isPortrait() ? 210 : 214; }
int rowX(int index) {
    return DisplayConfig_isPortrait() ? 8 + (index % 2) * 154 : 306;
}
int rowY(int index) {
    return DisplayConfig_isPortrait() ? 250 + (index / 2) * 32
        : GRAPH_Y + index * (ROW_HEIGHT + ROW_GAP);
}
int rowWidth() { return DisplayConfig_isPortrait() ? 150 : 166; }

lv_obj_t *container = nullptr;
lv_obj_t *chart = nullptr;
lv_chart_series_t *referenceSeries = nullptr;
lv_chart_series_t *curveSeries = nullptr;
lv_obj_t *selectedMarker = nullptr;
lv_obj_t *rows[ITEM_COUNT] = {nullptr};
lv_obj_t *rowLabels[ITEM_COUNT] = {nullptr};
lv_obj_t *adjustButtons[3] = {nullptr};
lv_obj_t *adjustHitAreas[3] = {nullptr};
lv_obj_t *adjustLabels[3] = {nullptr};
UiCurveEditorView_ActivateFn activateCallback = nullptr;
UiCurveEditorView_FocusFn focusCallback = nullptr;
int selectedItem = 0;
int draggingPoint = -1;
int pressedAdjust = -1;
bool adjustRepeated = false;
ThrottleCurveConfig visibleCurve;
bool visibleReverseCurve = false;

constexpr int ADJUST_ACTIONS[3] = {
    UI_CURVE_ACTION_DECREMENT,
    UI_CURVE_ACTION_INCREMENT,
    UI_CURVE_ACTION_LINEAR
};

ThrottleCurveSideConfig &visibleSide() {
    return visibleReverseCurve
        ? visibleCurve.brakeReverse
        : visibleCurve.forward;
}

bool pointInside(lv_event_t *event, lv_obj_t *object) {
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr || object == nullptr) return false;
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(object, &area);
    return point.x >= area.x1 && point.x <= area.x2 &&
        point.y >= area.y1 && point.y <= area.y2;
}

void refreshRows() {
    for (int index = 0; index < ITEM_COUNT; index++) {
        const bool highlighted = index == selectedItem;
        UiTheme::styleCard(rows[index], highlighted);
        lv_obj_set_style_text_color(
            rowLabels[index],
            highlighted ? UiTheme::text() : UiTheme::muted(), 0
        );
    }
    lv_obj_set_style_text_color(
        rowLabels[0],
        visibleSide().enabled ? UiTheme::success() : UiTheme::danger(),
        0
    );
}

void updateMarker() {
    if (selectedMarker == nullptr || chart == nullptr || curveSeries == nullptr) return;
    if (selectedItem < 2 || selectedItem > 6) {
        UiTheme::setVisible(selectedMarker, false);
        return;
    }

    // Refresh point coordinates before moving the marker.
    lv_obj_update_layout(chart);

    lv_point_t point;
    lv_chart_get_point_pos_by_id(
        chart, curveSeries, (uint32_t)(selectedItem - 2), &point
    );

    // Chart points are relative to the chart bounding box in LVGL 9.
    lv_obj_set_pos(selectedMarker, GRAPH_X + point.x - 5, GRAPH_Y + point.y - 5);
    UiTheme::setVisible(selectedMarker, true);
}

void focusItem(int index) {
    if (index < 0 || index >= ITEM_COUNT) return;
    const bool changed = index != selectedItem;
    selectedItem = index;
    refreshRows();
    updateMarker();
    if (changed && focusCallback != nullptr) focusCallback(index);
}

void handleRowInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    const int index = (int)(intptr_t)lv_event_get_user_data(event);
    if (code == LV_EVENT_PRESSED) {
        focusItem(index);
    } else if (
        code == LV_EVENT_RELEASED &&
        pointInside(event, rows[index]) &&
        activateCallback != nullptr
    ) {
        activateCallback(index);
    }
}

void handleChartInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (
        code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING &&
        code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST
    ) return;
    if (code == LV_EVENT_PRESS_LOST) {
        draggingPoint = -1;
        return;
    }

    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr) return;
    lv_point_t touch;
    lv_area_t area;
    lv_indev_get_point(indev, &touch);
    lv_obj_get_content_coords(chart, &area);
    const int width = area.x2 - area.x1;
    const int height = area.y2 - area.y1;
    if (width <= 0 || height <= 0) return;

    if (code == LV_EVENT_PRESSED) {
        const int relativeX = constrain((int)touch.x - area.x1, 0, width);
        draggingPoint = constrain((relativeX * 4 + width / 2) / width, 0, 4);
        focusItem(draggingPoint + 2);
    }
    if (draggingPoint < 0 || draggingPoint >= 5) return;

    const int relativeY = constrain((int)touch.y - area.y1, 0, height);
    int value = 100 - (relativeY * 100) / height;
    value = ((value + 2) / 5) * 5;
    value = ThrottleCurveUtils_clampPowerPoint(value);

    ThrottleCurveSideConfig &curve = visibleSide();
    if (curve.points[draggingPoint] != value) {
        curve.points[draggingPoint] = (int8_t)value;
        curve.enabled = true;
        int32_t *values = lv_chart_get_series_y_array(chart, curveSeries);
        values[draggingPoint] = value;
        static const int inputs[5] = {0, 25, 50, 75, 100};
        lv_label_set_text_fmt(
            rowLabels[draggingPoint + 2],
            "%d%% -> %d%%",
            inputs[draggingPoint],
            value
        );
        lv_label_set_text(rowLabels[0], "CURVE  ON");
        refreshRows();
        lv_chart_refresh(chart);
        updateMarker();
        if (activateCallback != nullptr) {
            activateCallback(
                UiCurveEditorView_pointValueAction(
                    (uint8_t)draggingPoint,
                    (int8_t)value
                )
            );
        }
    }
    if (code == LV_EVENT_RELEASED) draggingPoint = -1;
}

void handleAdjustInput(lv_event_t *event) {
    if (activateCallback == nullptr) return;
    const lv_event_code_t code = lv_event_get_code(event);
    if (
        code != LV_EVENT_PRESSED &&
        code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST &&
        code != LV_EVENT_LONG_PRESSED_REPEAT
    ) return;

    const int index = (int)(intptr_t)lv_event_get_user_data(event);
    if (index < 0 || index >= 3) return;

    if (code == LV_EVENT_PRESSED) {
        pressedAdjust = index;
        adjustRepeated = false;
        UiTheme::styleButton(adjustButtons[index], true, false);
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        if (pressedAdjust >= 0) {
            UiTheme::styleButton(adjustButtons[pressedAdjust], false, false);
        }
        pressedAdjust = -1;
        adjustRepeated = false;
        return;
    }
    if (code == LV_EVENT_LONG_PRESSED_REPEAT) {
        if (
            pressedAdjust == index && index < 2 &&
            pointInside(event, adjustHitAreas[index])
        ) {
            adjustRepeated = true;
            activateCallback(ADJUST_ACTIONS[index]);
        }
        return;
    }

    const bool activate = pressedAdjust == index && !adjustRepeated &&
        pointInside(event, adjustHitAreas[index]);
    UiTheme::styleButton(adjustButtons[index], false, false);
    pressedAdjust = -1;
    adjustRepeated = false;
    if (activate) activateCallback(ADJUST_ACTIONS[index]);
}

void makeAdjustButton(
    int index,
    int x,
    int width,
    const char *text
) {
    adjustButtons[index] = UiTheme::createPanel(container, UiTheme::surface());
    lv_obj_set_pos(adjustButtons[index], x,
        DisplayConfig_isPortrait() ? 405 : 256);
    lv_obj_set_size(adjustButtons[index], width, 27);
    UiTheme::styleButton(adjustButtons[index], false, false);
    lv_obj_clear_flag(adjustButtons[index], LV_OBJ_FLAG_CLICKABLE);
    adjustLabels[index] = lv_label_create(adjustButtons[index]);
    lv_obj_set_style_text_font(adjustLabels[index], &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(adjustLabels[index], UiTheme::text(), 0);
    lv_label_set_text(adjustLabels[index], text);
    lv_obj_center(adjustLabels[index]);

    // Use the full lower band as the touch target. The visible controls stay compact, while small finger drift
    // and the physical display edge no longer cause a missed release.
    static const int HIT_X[3] = {0, 83, 161};
    static const int HIT_WIDTH[3] = {83, 78, 147};
    const int portraitSegment = DisplayConfig_width() / 3;
    adjustHitAreas[index] = lv_obj_create(container);
    lv_obj_remove_style_all(adjustHitAreas[index]);
    lv_obj_set_pos(adjustHitAreas[index],
        DisplayConfig_isPortrait() ? index * portraitSegment : HIT_X[index],
        DisplayConfig_isPortrait() ? 397 : 248);
    lv_obj_set_size(adjustHitAreas[index],
        DisplayConfig_isPortrait()
            ? (index == 2
                ? DisplayConfig_width() - index * portraitSegment
                : portraitSegment)
            : HIT_WIDTH[index],
        DisplayConfig_isPortrait() ? 47 : 36);
    lv_obj_set_style_bg_opa(adjustHitAreas[index], LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(adjustHitAreas[index], LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(adjustHitAreas[index], LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        adjustHitAreas[index],
        handleAdjustInput,
        LV_EVENT_ALL,
        reinterpret_cast<void *>((intptr_t)index)
    );
}

}  // namespace

void UiCurveEditorView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;
    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(
        container,
        DisplayConfig_width(),
        DisplayConfig_height() - UI_CONTENT_Y
    );

    lv_obj_t *axis = lv_label_create(container);
    lv_obj_set_style_text_font(axis, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(axis, UiTheme::muted(), 0);
    lv_label_set_text(axis, "POWER %");
    lv_obj_align(axis, LV_ALIGN_TOP_RIGHT, -8, 7);

    chart = lv_chart_create(container);
    lv_obj_clear_flag(container, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(chart, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(chart, GRAPH_X, GRAPH_Y);
    lv_obj_set_size(chart, graphWidth(), graphHeight());
    lv_obj_set_style_bg_color(chart, UiTheme::surface(), 0);
    lv_obj_set_style_border_width(chart, 1, 0);
    lv_obj_set_style_border_color(chart, UiTheme::border(), 0);
    lv_obj_set_style_radius(chart, UiTheme::cardRadius(), 0);
    lv_obj_set_style_line_color(chart, UiTheme::track(), LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 1, LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 3, LV_PART_ITEMS);
    lv_obj_set_style_width(chart, 7, LV_PART_INDICATOR);
    lv_obj_set_style_height(chart, 7, LV_PART_INDICATOR);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, 5);
    lv_chart_set_axis_range(chart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    lv_chart_set_div_line_count(chart, 5, 5);
    lv_obj_add_flag(chart, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(chart, handleChartInput, LV_EVENT_ALL, nullptr);

    referenceSeries = lv_chart_add_series(
        chart, UiTheme::muted(), LV_CHART_AXIS_PRIMARY_Y
    );
    curveSeries = lv_chart_add_series(
        chart, UiTheme::accent(), LV_CHART_AXIS_PRIMARY_Y
    );
    const int reference[5] = {0, 25, 50, 75, 100};
    for (int index = 0; index < 5; index++) {
        lv_chart_set_next_value(chart, referenceSeries, reference[index]);
        lv_chart_set_next_value(chart, curveSeries, reference[index]);
    }

    selectedMarker = UiTheme::createPanel(container, UiTheme::warning());
    lv_obj_set_size(selectedMarker, 10, 10);
    lv_obj_set_style_radius(selectedMarker, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(selectedMarker, 2, 0);
    lv_obj_set_style_border_color(selectedMarker, UiTheme::text(), 0);
    lv_obj_clear_flag(selectedMarker, LV_OBJ_FLAG_CLICKABLE);

    for (int index = 0; index < ITEM_COUNT; index++) {
        rows[index] = UiTheme::createPanel(container, UiTheme::surface());
        lv_obj_set_pos(rows[index], rowX(index), rowY(index));
        lv_obj_set_size(rows[index], rowWidth(), ROW_HEIGHT);
        UiTheme::styleCard(rows[index], false);
        lv_obj_add_flag(rows[index], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            rows[index], handleRowInput, LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)index)
        );

        rowLabels[index] = lv_label_create(rows[index]);
        lv_obj_set_style_text_font(rowLabels[index], &lv_font_montserrat_14, 0);
        lv_obj_align(rowLabels[index], LV_ALIGN_LEFT_MID, 8, 0);
    }

    makeAdjustButton(0, GRAPH_X, 72, "-5");
    makeAdjustButton(1, GRAPH_X + 78, 72, "+5");
    makeAdjustButton(
        2,
        GRAPH_X + 156,
        graphWidth() - 156,
        "LINEAR"
    );

    UiCurveEditorView_hide();
}

void UiCurveEditorView_setActivateCallback(UiCurveEditorView_ActivateFn callback) {
    activateCallback = callback;
}

void UiCurveEditorView_setFocusCallback(UiCurveEditorView_FocusFn callback) {
    focusCallback = callback;
}

void UiCurveEditorView_show(
    const ThrottleCurveConfig &curve,
    bool reverseCurve,
    int selectedIndex
) {
    if (container == nullptr || curveSeries == nullptr) return;
    visibleCurve = curve;
    visibleReverseCurve = reverseCurve;
    ThrottleCurveSideConfig &side = visibleSide();
    draggingPoint = -1;
    selectedItem = constrain(selectedIndex, 0, ITEM_COUNT - 1);
    int32_t *values = lv_chart_get_series_y_array(chart, curveSeries);
    for (int index = 0; index < 5; index++) values[index] = side.points[index];
    lv_label_set_text_fmt(rowLabels[0], "CURVE  %s", side.enabled ? "ON" : "OFF");
    lv_label_set_text_fmt(
        rowLabels[1],
        "%s  >",
        reverseCurve ? "REVERSE" : "FORWARD"
    );
    const int inputs[5] = {0, 25, 50, 75, 100};
    for (int index = 0; index < 5; index++) {
        lv_label_set_text_fmt(
            rowLabels[index + 2],
            "%d%% -> %d%%",
            inputs[index],
            side.points[index]
        );
    }
    lv_chart_refresh(chart);
    refreshRows();
    updateMarker();
    UiTheme::setVisible(container, true);
}

void UiCurveEditorView_hide() {
    UiTheme::setVisible(container, false);
}

void UiCurveEditorView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
    chart = nullptr;
    curveSeries = nullptr;
}
