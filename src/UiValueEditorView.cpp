#include "UiValueEditorView.h"

#include <stdint.h>
#include <string.h>

#include "DisplayConfig.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_20);

static constexpr int MAX_FIELDS = 3;
static constexpr int ACTION_COUNT = 3;

static lv_obj_t *container = nullptr;
static lv_obj_t *contextLabel = nullptr;
static lv_obj_t *fieldCards[MAX_FIELDS];
static lv_obj_t *fieldLabels[MAX_FIELDS];
static lv_obj_t *fieldValues[MAX_FIELDS];
static lv_obj_t *fieldMeters[MAX_FIELDS];
static lv_obj_t *actionButtons[ACTION_COUNT];
static lv_obj_t *actionHitAreas[ACTION_COUNT];
static lv_obj_t *actionLabels[ACTION_COUNT];
static UiValueEditorView_ActivateFn activateCallback = nullptr;
static UiValueEditorView_FocusFn focusCallback = nullptr;
static int visibleFieldCount = 0;
static int physicalSelectedField = 0;
static int pressedActionIndex = -1;

static constexpr int ACTION_IDS[ACTION_COUNT] = {
    UI_VALUE_ACTION_DECREMENT,
    UI_VALUE_ACTION_SAVE,
    UI_VALUE_ACTION_INCREMENT
};

static bool releaseInside(lv_event_t *event, lv_obj_t *object) {
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr || object == nullptr) return false;
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(object, &area);
    return point.x >= area.x1 && point.x <= area.x2 &&
        point.y >= area.y1 && point.y <= area.y2;
}

static void refreshFieldSelection() {
    for (int index = 0; index < visibleFieldCount; index++) {
        const bool selected = index == physicalSelectedField;
        UiTheme::styleCard(fieldCards[index], selected);
        lv_obj_set_style_text_color(
            fieldLabels[index],
            selected ? UiTheme::accentSoft() : UiTheme::muted(), 0
        );
    }
}

static void handleFieldInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_RELEASED) return;
    const intptr_t field = (intptr_t)lv_event_get_user_data(event);
    if (field < 0 || field >= visibleFieldCount) return;
    if (code == LV_EVENT_PRESSED) {
        if (physicalSelectedField == (int)field) return;
        physicalSelectedField = (int)field;
        refreshFieldSelection();
        if (focusCallback != nullptr) focusCallback((int)field);
        return;
    }
    if (
        releaseInside(event, fieldCards[field]) &&
        activateCallback != nullptr
    ) activateCallback((int)field);
}

static void handleActionInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST) return;

    const int index = (int)(intptr_t)lv_event_get_user_data(event);
    if (index < 0 || index >= ACTION_COUNT) return;
    if (code == LV_EVENT_PRESSED) {
        pressedActionIndex = index;
        UiTheme::styleButton(actionButtons[index], true, index == 1);
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        if (pressedActionIndex >= 0) {
            UiTheme::styleButton(
                actionButtons[pressedActionIndex],
                false,
                pressedActionIndex == 1
            );
        }
        pressedActionIndex = -1;
        return;
    }

    const bool activate = pressedActionIndex == index &&
        releaseInside(event, actionHitAreas[index]);
    UiTheme::styleButton(actionButtons[index], false, index == 1);
    pressedActionIndex = -1;
    if (activate && activateCallback != nullptr) {
        activateCallback(ACTION_IDS[index]);
    }
}

void UiValueEditorView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(
        container,
        DisplayConfig_width(),
        DisplayConfig_height() - UI_CONTENT_Y
    );

    const int margin = UiTheme::screenMargin();

    contextLabel = lv_label_create(container);
    lv_obj_set_style_text_font(contextLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(contextLabel, UiTheme::success(), 0);
    lv_obj_align(
        contextLabel,
        LV_ALIGN_TOP_RIGHT,
        -margin,
        DISPLAY_CLASS_SMALL ? 1 : 10
    );

    for (int i = 0; i < MAX_FIELDS; i++) {
        fieldCards[i] = UiTheme::createPanel(container, UiTheme::surface());
        UiTheme::styleCard(fieldCards[i], false);
        lv_obj_add_flag(fieldCards[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            fieldCards[i],
            handleFieldInput,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)i)
        );

        fieldLabels[i] = lv_label_create(fieldCards[i]);
        lv_obj_set_style_text_font(fieldLabels[i], UiTheme::bodyFont(), 0);
        lv_obj_set_style_text_color(fieldLabels[i], UiTheme::muted(), 0);

        fieldValues[i] = lv_label_create(fieldCards[i]);
        lv_obj_set_style_text_color(fieldValues[i], UiTheme::text(), 0);
        lv_label_set_long_mode(fieldValues[i], LV_LABEL_LONG_MODE_DOTS);

        fieldMeters[i] = lv_bar_create(fieldCards[i]);
        lv_bar_set_range(fieldMeters[i], -100, 100);
        lv_bar_set_mode(fieldMeters[i], LV_BAR_MODE_SYMMETRICAL);
        lv_obj_set_style_bg_color(fieldMeters[i], UiTheme::track(), LV_PART_MAIN);
        lv_obj_set_style_bg_color(fieldMeters[i], UiTheme::accent(), LV_PART_INDICATOR);
        lv_obj_set_style_radius(fieldMeters[i], 0, LV_PART_MAIN);
        lv_obj_set_style_radius(fieldMeters[i], 0, LV_PART_INDICATOR);
    }

    for (int i = 0; i < ACTION_COUNT; i++) {
        actionButtons[i] = UiTheme::createPanel(container, UiTheme::surface());
        UiTheme::styleButton(actionButtons[i], false, false);
        lv_obj_clear_flag(actionButtons[i], LV_OBJ_FLAG_CLICKABLE);

        actionHitAreas[i] = lv_obj_create(container);
        lv_obj_remove_style_all(actionHitAreas[i]);
        lv_obj_add_flag(actionHitAreas[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(actionHitAreas[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(
            actionHitAreas[i],
            handleActionInput,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)i)
        );

        actionLabels[i] = lv_label_create(actionButtons[i]);
        lv_obj_set_style_text_font(actionLabels[i], UiTheme::bodyFont(), 0);
        lv_obj_set_style_text_color(actionLabels[i], UiTheme::muted(), 0);
        lv_obj_center(actionLabels[i]);
    }

    UiValueEditorView_hide();
}

void UiValueEditorView_setActivateCallback(UiValueEditorView_ActivateFn callback) {
    activateCallback = callback;
}

void UiValueEditorView_setFocusCallback(UiValueEditorView_FocusFn callback) {
    focusCallback = callback;
}

void UiValueEditorView_show(
    const char *title,
    const char *context,
    const UiValueEditorField fields[],
    int fieldCount,
    int selectedField,
    const UiValueEditorActions &actions
) {
    if (container == nullptr) return;
    (void)title;
    if (fieldCount < 0) fieldCount = 0;
    if (fieldCount > MAX_FIELDS) fieldCount = MAX_FIELDS;
    visibleFieldCount = fieldCount;
    physicalSelectedField = selectedField;

    const int margin = UiTheme::screenMargin();
    const int gap = UiTheme::cardGap();
    const int fieldsY = DISPLAY_CLASS_SMALL ? 16 : 32;
    const int actionHeight = DISPLAY_CLASS_SMALL ? 17 : 34;
    const int bottomMargin = DISPLAY_CLASS_SMALL ? 3 : 8;
    const int viewHeight = DisplayConfig_height() - UI_CONTENT_Y;
    const int actionY = viewHeight - bottomMargin - actionHeight;
    const int fieldBottom = actionY - (DISPLAY_CLASS_SMALL ? 4 : 8);
    const int fieldAreaHeight = fieldBottom - fieldsY;
    const int rowHeight = fieldCount > 0
        ? (fieldAreaHeight - gap * (fieldCount - 1)) / fieldCount
        : 0;

    lv_label_set_text(contextLabel, context != nullptr ? context : "");

    for (int i = 0; i < MAX_FIELDS; i++) {
        const bool populated = fields != nullptr && i < fieldCount;
        UiTheme::setVisible(fieldCards[i], populated);
        if (!populated) continue;

        const bool selected = i == physicalSelectedField;
        lv_obj_set_pos(fieldCards[i], margin, fieldsY + i * (rowHeight + gap));
        lv_obj_set_size(fieldCards[i], DisplayConfig_width() - margin * 2,
            rowHeight);
        UiTheme::styleCard(fieldCards[i], selected);

        lv_label_set_text(fieldLabels[i], fields[i].label != nullptr ? fields[i].label : "");
        lv_label_set_text(fieldValues[i], fields[i].value != nullptr ? fields[i].value : "");
        lv_obj_set_style_text_color(
            fieldLabels[i],
            selected ? UiTheme::accentSoft() : UiTheme::muted(),
            0
        );

        const int contentLeft = DISPLAY_CLASS_SMALL ? 8 : 18;
        const int contentRight = DISPLAY_CLASS_SMALL ? 6 : 16;
        const bool largeValue = fieldCount == 1;
        if (largeValue) {
            lv_obj_align(fieldLabels[i], LV_ALIGN_TOP_LEFT, contentLeft, 2);
        } else {
            lv_obj_align(
                fieldLabels[i],
                LV_ALIGN_LEFT_MID,
                contentLeft,
                fields[i].showMeter ? -3 : 0
            );
        }
        lv_obj_set_style_text_font(
            fieldValues[i],
            largeValue ? UiTheme::heroFont() : UiTheme::bodyFont(),
            0
        );
        lv_obj_set_width(
            fieldValues[i],
            largeValue
                ? (DisplayConfig_width() - margin * 2 - contentLeft -
                    contentRight)
                : (DisplayConfig_width() / 2)
        );
        lv_obj_set_style_text_align(
            fieldValues[i],
            largeValue ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_RIGHT,
            0
        );
        if (largeValue) {
            lv_obj_align(fieldValues[i], LV_ALIGN_CENTER, 0, fields[i].showMeter ? -2 : 2);
        } else {
            lv_obj_align(fieldValues[i], LV_ALIGN_RIGHT_MID, -contentRight, fields[i].showMeter ? -3 : 0);
        }

        UiTheme::setVisible(fieldMeters[i], fields[i].showMeter);
        if (fields[i].showMeter) {
            lv_obj_set_size(fieldMeters[i], DisplayConfig_width() -
                margin * 2 - contentLeft - contentRight, 4);
            lv_obj_align(fieldMeters[i], LV_ALIGN_BOTTOM_MID, 0, -2);
            int meterValue = fields[i].meterValue;
            if (meterValue < -100) meterValue = -100;
            if (meterValue > 100) meterValue = 100;
            lv_bar_set_value(fieldMeters[i], meterValue, LV_ANIM_OFF);
        }
    }

    const char *actionTexts[ACTION_COUNT] = {
        actions.left,
        actions.center,
        actions.right
    };
    const int actionGap = DISPLAY_CLASS_SMALL ? 4 : 6;
    int visibleActionCount = 0;
    for (int i = 0; i < ACTION_COUNT; i++) {
        if (actionTexts[i] != nullptr && actionTexts[i][0] != '\0') {
            visibleActionCount++;
        }
    }
    const int actionWidth = visibleActionCount > 0
        ? (DisplayConfig_width() - margin * 2 -
            actionGap * (visibleActionCount - 1)) / visibleActionCount
        : 0;

    int visibleActionIndex = 0;
    for (int i = 0; i < ACTION_COUNT; i++) {
        const bool visible = actionTexts[i] != nullptr && actionTexts[i][0] != '\0';
        UiTheme::setVisible(actionButtons[i], visible);
        UiTheme::setVisible(actionHitAreas[i], visible);
        if (!visible) continue;

        const int buttonX =
            margin + visibleActionIndex * (actionWidth + actionGap);
        lv_obj_set_pos(actionButtons[i], buttonX, actionY);
        lv_obj_set_size(actionButtons[i], actionWidth, actionHeight);

    // Extend hit targets to the lower screen edge.
        const int hitLeft = visibleActionIndex == 0
            ? 0
            : buttonX - actionGap / 2;
        const int hitRight = visibleActionIndex == visibleActionCount - 1
            ? DisplayConfig_width()
            : buttonX + actionWidth + (actionGap + 1) / 2;
        const int hitTop = actionY - (DISPLAY_CLASS_SMALL ? 2 : 6);
        lv_obj_set_pos(actionHitAreas[i], hitLeft, hitTop);
        lv_obj_set_size(
            actionHitAreas[i],
            hitRight - hitLeft,
            viewHeight - hitTop
        );
        lv_obj_move_foreground(actionHitAreas[i]);

        lv_label_set_text(actionLabels[i], actionTexts[i]);
        lv_obj_center(actionLabels[i]);

        const bool primary = i == 1;
        UiTheme::styleButton(actionButtons[i], false, primary);
        lv_obj_set_style_text_color(
            actionLabels[i],
            primary ? UiTheme::text() : UiTheme::muted(),
            0
        );
        visibleActionIndex++;
    }

    refreshFieldSelection();

    UiTheme::setVisible(container, true);
}

void UiValueEditorView_updateFieldValue(int fieldIndex, const char *value) {
    if (
        container == nullptr ||
        lv_obj_has_flag(container, LV_OBJ_FLAG_HIDDEN) ||
        fieldIndex < 0 ||
        fieldIndex >= visibleFieldCount ||
        fieldValues[fieldIndex] == nullptr
    ) return;
    const char *safeValue = value != nullptr ? value : "";
    const char *currentValue = lv_label_get_text(fieldValues[fieldIndex]);
    if (currentValue != nullptr && strcmp(currentValue, safeValue) == 0) return;
    lv_label_set_text(fieldValues[fieldIndex], safeValue);
}

void UiValueEditorView_updateFieldMeter(int fieldIndex, int meterValue) {
    if (
        fieldIndex < 0 || fieldIndex >= visibleFieldCount ||
        fieldMeters[fieldIndex] == nullptr
    ) return;
    if (meterValue < -100) meterValue = -100;
    if (meterValue > 100) meterValue = 100;
    lv_bar_set_value(fieldMeters[fieldIndex], meterValue, LV_ANIM_OFF);
}

void UiValueEditorView_updateContext(const char *context) {
    if (contextLabel == nullptr) return;
    lv_label_set_text(contextLabel, context != nullptr ? context : "");
}

void UiValueEditorView_hide() {
    pressedActionIndex = -1;
    UiTheme::setVisible(container, false);
}

void UiValueEditorView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
}
