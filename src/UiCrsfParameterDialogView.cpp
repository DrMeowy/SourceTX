#include "UiCrsfParameterDialogView.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "DisplayConfig.h"
#include "UiTheme.h"
#include "UiValueEditorView.h"

namespace {

constexpr int ROW_HEIGHT = 38;
constexpr int VISIBLE_ROWS = 6;
int cardWidth() {
    const int available = DisplayConfig_width() - 24;
    return available < 420 ? available : 420;
}
int cardMaxHeight() {
    const int available = DisplayConfig_height() - 24;
    return available < 288 ? available : 288;
}

lv_obj_t *overlay = nullptr;
lv_obj_t *card = nullptr;
lv_obj_t *titleLabel = nullptr;
lv_obj_t *closeButton = nullptr;
lv_obj_t *closeLabel = nullptr;
lv_obj_t *viewport = nullptr;
lv_obj_t *contentSpacer = nullptr;
lv_obj_t *rowCards[UI_CRSF_DIALOG_MAX_ROWS] = {nullptr};
lv_obj_t *rowLabels[UI_CRSF_DIALOG_MAX_ROWS] = {nullptr};
lv_obj_t *rowValues[UI_CRSF_DIALOG_MAX_ROWS] = {nullptr};
lv_obj_t *rowChevrons[UI_CRSF_DIALOG_MAX_ROWS] = {nullptr};
lv_obj_t *rowDropdowns[UI_CRSF_DIALOG_MAX_ROWS] = {nullptr};
uint8_t rowParameterIds[UI_CRSF_DIALOG_MAX_ROWS] = {0};
int rowOptionActions[UI_CRSF_DIALOG_MAX_ROWS] = {0};
int activeRowCount = 0;
bool updatingDropdowns = false;

lv_obj_t *valueContext = nullptr;
lv_obj_t *valueLabel = nullptr;
lv_obj_t *valueButtons[3] = {nullptr};
lv_obj_t *valueButtonLabels[3] = {nullptr};

UiCrsfParameterDialogView_ActivateFn activateCallback = nullptr;
int pressedAction = -1;
char previousFolderTitle[48] = "";

void closeDropdowns() {
    for (lv_obj_t *dropdown : rowDropdowns) {
        if (dropdown != nullptr) lv_dropdown_close(dropdown);
    }
}

void handleViewportScroll(lv_event_t *) {
    closeDropdowns();
}

void handleOutsidePress(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_PRESSED) closeDropdowns();
}

bool releaseInside(lv_event_t *event, lv_obj_t *object) {
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr || object == nullptr) return false;
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(object, &area);
    return point.x >= area.x1 && point.x <= area.x2 &&
        point.y >= area.y1 && point.y <= area.y2;
}

void styleButton(lv_obj_t *button, bool pressed, bool danger = false) {
    if (button == nullptr) return;
    UiTheme::styleButton(button, pressed, true);
    if (danger) {
        lv_obj_set_style_bg_color(button, UiTheme::danger(), 0);
        lv_obj_set_style_border_color(button, UiTheme::danger(), 0);
    }
}

void handleAction(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST) return;
    const int action = (int)(intptr_t)lv_event_get_user_data(event);
    lv_obj_t *target = lv_event_get_current_target_obj(event);
    if (code == LV_EVENT_PRESSED) {
        closeDropdowns();
        pressedAction = action;
        styleButton(target, true);
        return;
    }
    const bool activate = code == LV_EVENT_RELEASED &&
        pressedAction == action && releaseInside(event, target);
    pressedAction = -1;
    styleButton(target, false);
    if (activate && activateCallback != nullptr) activateCallback(action);
}

void handleRow(lv_event_t *event) {
    const int row = (int)(intptr_t)lv_event_get_user_data(event);
    if (row < 0 || row >= activeRowCount) return;
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST) return;
    const int action = UI_CRSF_DIALOG_ACTION_PARAMETER_BASE +
        rowParameterIds[row];
    if (code == LV_EVENT_PRESSED) {
        closeDropdowns();
        pressedAction = action;
        lv_obj_set_style_bg_color(
            rowCards[row], UiTheme::surfaceSelected(), 0);
        return;
    }
    const bool activate = code == LV_EVENT_RELEASED &&
        pressedAction == action && releaseInside(event, rowCards[row]);
    pressedAction = -1;
    lv_obj_set_style_bg_color(rowCards[row], UiTheme::surface(), 0);
    if (activate && activateCallback != nullptr) activateCallback(action);
}

void styleDropdown(lv_obj_t *dropdown) {
    lv_dropdown_set_symbol(dropdown, LV_SYMBOL_DOWN);
    lv_obj_set_style_bg_color(dropdown, UiTheme::button(), 0);
    lv_obj_set_style_text_color(dropdown, UiTheme::text(), 0);
    lv_obj_set_style_text_font(dropdown, UiTheme::bodyFont(), 0);
    lv_obj_set_style_border_width(dropdown, 1, 0);
    lv_obj_set_style_border_color(dropdown, UiTheme::border(), 0);
    lv_obj_set_style_radius(dropdown, UiTheme::innerRadius(), 0);
    lv_obj_set_style_pad_left(dropdown, 8, 0);
    lv_obj_set_style_pad_right(dropdown, 7, 0);
    lv_obj_t *list = lv_dropdown_get_list(dropdown);
    lv_obj_clear_flag(list, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_style_bg_color(list, UiTheme::surface(), 0);
    lv_obj_set_style_text_color(list, UiTheme::text(), 0);
    lv_obj_set_style_text_font(list, UiTheme::bodyFont(), 0);
    lv_obj_set_style_border_width(list, 1, 0);
    lv_obj_set_style_border_color(list, UiTheme::border(), 0);
    lv_obj_set_style_radius(list, UiTheme::cardRadius(), 0);
    lv_obj_set_style_bg_color(
        list,
        UiTheme::accent(),
        (lv_style_selector_t)(
            (uint32_t)LV_PART_SELECTED | (uint32_t)LV_STATE_CHECKED)
    );
    lv_obj_set_style_text_color(
        list,
        lv_color_white(),
        (lv_style_selector_t)(
            (uint32_t)LV_PART_SELECTED | (uint32_t)LV_STATE_CHECKED)
    );
}

void handleDropdown(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED ||
        updatingDropdowns || activateCallback == nullptr) return;
    const int row = (int)(intptr_t)lv_event_get_user_data(event);
    if (row < 0 || row >= activeRowCount || rowOptionActions[row] == 0) return;
    activateCallback(
        rowOptionActions[row] +
        (int)lv_dropdown_get_selected(rowDropdowns[row])
    );
}

lv_obj_t *makeActionButton(
    lv_obj_t *parent,
    const char *text,
    int action
) {
    lv_obj_t *button = UiTheme::createPanel(parent, UiTheme::button());
    UiTheme::styleButton(button, false, true);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        button,
        handleAction,
        LV_EVENT_ALL,
        reinterpret_cast<void *>((intptr_t)action)
    );
    lv_obj_t *label = lv_label_create(button);
    lv_obj_set_style_text_font(label, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(label, UiTheme::text(), 0);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    return button;
}

void showMode(bool folderMode) {
    UiTheme::setVisible(viewport, folderMode);
    UiTheme::setVisible(valueContext, !folderMode);
    UiTheme::setVisible(valueLabel, !folderMode);
    for (lv_obj_t *button : valueButtons) {
        UiTheme::setVisible(button, !folderMode);
    }
}

}  // namespace

void UiCrsfParameterDialogView_begin(lv_obj_t *parent) {
    if (parent == nullptr || overlay != nullptr) return;

    overlay = UiTheme::createPanel(parent, lv_color_black());
    lv_obj_set_pos(overlay, 0, 0);
    lv_obj_set_size(overlay, DisplayConfig_width(), DisplayConfig_height());
    lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_70, 0);
    lv_obj_set_style_border_width(overlay, 0, 0);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        overlay, handleOutsidePress, LV_EVENT_PRESSED, nullptr);

    card = UiTheme::createPanel(overlay, UiTheme::surface());
    lv_obj_set_size(card, cardWidth(), 180);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0);
    UiTheme::styleCard(card, false);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, UiTheme::border(), 0);

    titleLabel = lv_label_create(card);
    lv_obj_set_width(titleLabel, cardWidth() - 150);
    lv_obj_set_style_text_align(titleLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(titleLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(titleLabel, UiTheme::text(), 0);
    lv_obj_align(titleLabel, LV_ALIGN_TOP_MID, 0, 14);

    closeButton = makeActionButton(
        card, "CLOSE", UI_CRSF_DIALOG_ACTION_CLOSE);
    closeLabel = lv_obj_get_child(closeButton, 0);
    lv_obj_set_size(closeButton, 68, 30);
    lv_obj_align(closeButton, LV_ALIGN_TOP_RIGHT, -10, 8);

    viewport = UiTheme::createPanel(card, UiTheme::surface());
    lv_obj_set_pos(viewport, 10, 48);
    lv_obj_set_size(viewport, cardWidth() - 20, 120);
    lv_obj_set_style_pad_all(viewport, 0, 0);
    lv_obj_set_style_border_width(viewport, 1, 0);
    lv_obj_set_style_border_color(viewport, UiTheme::border(), 0);
    lv_obj_set_style_radius(viewport, UiTheme::innerRadius(), 0);
    lv_obj_add_flag(viewport, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(viewport, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    lv_obj_clear_flag(viewport, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(viewport, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(viewport, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_event_cb(
        viewport, handleViewportScroll, LV_EVENT_SCROLL, nullptr);

    contentSpacer = lv_obj_create(viewport);
    lv_obj_set_size(contentSpacer, 1, 1);
    lv_obj_set_style_bg_opa(contentSpacer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(contentSpacer, 0, 0);
    lv_obj_clear_flag(contentSpacer, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(contentSpacer, LV_OBJ_FLAG_SCROLLABLE);

    const int rowWidth = cardWidth() - 22;
    for (int row = 0; row < UI_CRSF_DIALOG_MAX_ROWS; row++) {
        rowCards[row] = UiTheme::createPanel(viewport, UiTheme::surface());
        lv_obj_set_pos(rowCards[row], 0, row * ROW_HEIGHT);
        lv_obj_set_size(rowCards[row], rowWidth, ROW_HEIGHT);
        lv_obj_set_style_radius(rowCards[row], 0, 0);
        lv_obj_set_style_border_side(
            rowCards[row], LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(rowCards[row], 1, 0);
        lv_obj_set_style_border_color(rowCards[row], UiTheme::border(), 0);
        lv_obj_add_flag(rowCards[row], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            rowCards[row],
            handleRow,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)row)
        );

        rowLabels[row] = lv_label_create(rowCards[row]);
        lv_obj_set_width(rowLabels[row], 180);
        lv_label_set_long_mode(rowLabels[row], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_font(rowLabels[row], UiTheme::bodyFont(), 0);
        lv_obj_set_style_text_color(rowLabels[row], UiTheme::text(), 0);
        lv_obj_align(rowLabels[row], LV_ALIGN_LEFT_MID, 12, 0);

        rowValues[row] = lv_label_create(rowCards[row]);
        lv_obj_set_width(rowValues[row], 170);
        lv_label_set_long_mode(rowValues[row], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(rowValues[row], LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_style_text_font(rowValues[row], UiTheme::bodyFont(), 0);
        lv_obj_set_style_text_color(rowValues[row], UiTheme::muted(), 0);
        lv_obj_align(rowValues[row], LV_ALIGN_RIGHT_MID, -12, 0);

        rowChevrons[row] = lv_label_create(rowCards[row]);
        lv_obj_set_style_text_font(rowChevrons[row], UiTheme::bodyFont(), 0);
        lv_obj_set_style_text_color(rowChevrons[row], UiTheme::muted(), 0);
        lv_label_set_text(rowChevrons[row], LV_SYMBOL_RIGHT);
        lv_obj_align(rowChevrons[row], LV_ALIGN_RIGHT_MID, -12, 0);

        rowDropdowns[row] = lv_dropdown_create(viewport);
        lv_obj_set_size(rowDropdowns[row], 174, 30);
        styleDropdown(rowDropdowns[row]);
        lv_obj_add_event_cb(
            rowDropdowns[row],
            handleDropdown,
            LV_EVENT_VALUE_CHANGED,
            reinterpret_cast<void *>((intptr_t)row)
        );
        UiTheme::setVisible(rowCards[row], false);
        UiTheme::setVisible(rowDropdowns[row], false);
    }

    valueContext = lv_label_create(card);
    lv_obj_set_width(valueContext, cardWidth() - 48);
    lv_obj_set_style_text_align(valueContext, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(valueContext, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(valueContext, UiTheme::muted(), 0);
    lv_obj_align(valueContext, LV_ALIGN_TOP_MID, 0, 58);

    valueLabel = lv_label_create(card);
    lv_obj_set_width(valueLabel, cardWidth() - 48);
    lv_obj_set_style_text_align(valueLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(valueLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(valueLabel, UiTheme::text(), 0);
    lv_obj_align(valueLabel, LV_ALIGN_CENTER, 0, -4);

    static const char *const buttonText[] = {"-", "APPLY", "+"};
    static const int buttonActions[] = {
        UI_VALUE_ACTION_DECREMENT,
        UI_VALUE_ACTION_SAVE,
        UI_VALUE_ACTION_INCREMENT
    };
    for (int index = 0; index < 3; index++) {
        valueButtons[index] = makeActionButton(
            card, buttonText[index], buttonActions[index]);
        valueButtonLabels[index] = lv_obj_get_child(valueButtons[index], 0);
        lv_obj_set_size(valueButtons[index], index == 1 ? 124 : 94, 42);
    }
    lv_obj_align(valueButtons[0], LV_ALIGN_BOTTOM_LEFT, 18, -14);
    lv_obj_align(valueButtons[1], LV_ALIGN_BOTTOM_MID, 0, -14);
    lv_obj_align(valueButtons[2], LV_ALIGN_BOTTOM_RIGHT, -18, -14);

    UiCrsfParameterDialogView_hide();
}

void UiCrsfParameterDialogView_setActivateCallback(
    UiCrsfParameterDialogView_ActivateFn callback
) {
    activateCallback = callback;
}

void UiCrsfParameterDialogView_showFolder(
    const char *title,
    const UiCrsfParameterDialogRow rows[],
    int rowCount,
    int selectedRow
) {
    if (overlay == nullptr) return;
    showMode(true);
    pressedAction = -1;
    if (rowCount < 0) rowCount = 0;
    if (rowCount > UI_CRSF_DIALOG_MAX_ROWS) {
        rowCount = UI_CRSF_DIALOG_MAX_ROWS;
    }
    activeRowCount = rowCount;
    const int visibleRows = rowCount < VISIBLE_ROWS ? rowCount : VISIBLE_ROWS;
    int cardHeight =
        62 + (visibleRows > 1 ? visibleRows : 2) * ROW_HEIGHT;
    if (cardHeight < 138) cardHeight = 138;
    if (cardHeight > cardMaxHeight()) cardHeight = cardMaxHeight();
    lv_obj_set_size(card, cardWidth(), cardHeight);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_size(viewport, cardWidth() - 20, cardHeight - 58);
    lv_label_set_text(titleLabel, title == nullptr ? "ELRS OPTIONS" : title);
    lv_label_set_text(closeLabel, "CLOSE");
    lv_obj_set_size(contentSpacer, 1,
        rowCount * ROW_HEIGHT > cardHeight - 58
            ? rowCount * ROW_HEIGHT
            : cardHeight - 58);

    updatingDropdowns = true;
    for (int row = 0; row < UI_CRSF_DIALOG_MAX_ROWS; row++) {
        const bool populated = row < rowCount && rows != nullptr;
        UiTheme::setVisible(rowCards[row], populated);
        if (!populated) {
            UiTheme::setVisible(rowDropdowns[row], false);
            continue;
        }
        const UiCrsfParameterDialogRow &source = rows[row];
        rowParameterIds[row] = source.parameterId;
        rowOptionActions[row] = source.optionActionBase;
        lv_obj_set_style_bg_color(
            rowCards[row],
            row == selectedRow
                ? UiTheme::surfaceSelected()
                : UiTheme::surface(),
            0
        );
        lv_obj_set_style_text_color(
            rowValues[row],
            source.danger ? UiTheme::danger() : UiTheme::muted(),
            0
        );
        lv_label_set_text(
            rowLabels[row], source.name == nullptr ? "PARAMETER" : source.name);
        lv_label_set_text(
            rowValues[row], source.value == nullptr ? "" : source.value);
        const bool dropdown = source.options != nullptr &&
            source.options[0] != '\0' && source.optionActionBase != 0;
        UiTheme::setVisible(rowDropdowns[row], dropdown);
        UiTheme::setVisible(rowValues[row], !dropdown &&
            source.value != nullptr && source.value[0] != '\0');
        UiTheme::setVisible(rowChevrons[row], !dropdown &&
            (source.value == nullptr || source.value[0] == '\0'));
        if (dropdown) {
            const char *oldOptions = lv_dropdown_get_options(rowDropdowns[row]);
            if (oldOptions == nullptr || strcmp(oldOptions, source.options) != 0) {
                lv_dropdown_set_options(rowDropdowns[row], source.options);
            }
            lv_dropdown_set_selected(
                rowDropdowns[row],
                source.selectedOption < 0 ? 0 : source.selectedOption
            );
            lv_obj_set_pos(
                rowDropdowns[row],
                cardWidth() - 20 - 184,
                row * ROW_HEIGHT + 4
            );
        } else {
            lv_dropdown_close(rowDropdowns[row]);
        }
    }
    updatingDropdowns = false;

    const char *safeTitle = title == nullptr ? "" : title;
    if (strncmp(previousFolderTitle, safeTitle,
            sizeof(previousFolderTitle) - 1) != 0) {
        snprintf(previousFolderTitle, sizeof(previousFolderTitle), "%s", safeTitle);
        lv_obj_scroll_to_y(viewport, 0, LV_ANIM_OFF);
    } else if (selectedRow >= 0 && selectedRow < rowCount) {
        lv_obj_scroll_to_view(rowCards[selectedRow], LV_ANIM_OFF);
    }
    UiTheme::setVisible(overlay, true);
    lv_obj_move_foreground(overlay);
}

void UiCrsfParameterDialogView_showValue(
    const char *title,
    const char *context,
    const char *value,
    bool editable
) {
    if (overlay == nullptr) return;
    showMode(false);
    pressedAction = -1;
    activeRowCount = 0;
    previousFolderTitle[0] = '\0';
    lv_obj_set_size(card, cardWidth(), 196);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0);
    lv_label_set_text(titleLabel, title == nullptr ? "ELRS PARAMETER" : title);
    lv_label_set_text(closeLabel, "CLOSE");
    lv_label_set_text(valueContext, context == nullptr ? "" : context);
    lv_label_set_text(valueLabel, value == nullptr ? "--" : value);
    UiTheme::setVisible(valueButtons[0], editable);
    UiTheme::setVisible(valueButtons[2], editable);
    lv_label_set_text(valueButtonLabels[1], editable ? "APPLY" : "BACK");
    lv_obj_set_size(valueButtons[1], editable ? 124 : 180, 42);
    UiTheme::setVisible(overlay, true);
    lv_obj_move_foreground(overlay);
}

void UiCrsfParameterDialogView_hide() {
    pressedAction = -1;
    activeRowCount = 0;
    closeDropdowns();
    UiTheme::setVisible(overlay, false);
}

void UiCrsfParameterDialogView_release() {
    if (overlay != nullptr) {
        closeDropdowns();
        lv_obj_delete_async(overlay);
    }
    overlay = nullptr;
    card = nullptr;
    titleLabel = nullptr;
    closeButton = nullptr;
    closeLabel = nullptr;
    viewport = nullptr;
    contentSpacer = nullptr;
    for (int row = 0; row < UI_CRSF_DIALOG_MAX_ROWS; row++) {
        rowCards[row] = nullptr;
        rowLabels[row] = nullptr;
        rowValues[row] = nullptr;
        rowChevrons[row] = nullptr;
        rowDropdowns[row] = nullptr;
        rowParameterIds[row] = 0;
        rowOptionActions[row] = 0;
    }
    valueContext = nullptr;
    valueLabel = nullptr;
    for (int index = 0; index < 3; index++) {
        valueButtons[index] = nullptr;
        valueButtonLabels[index] = nullptr;
    }
    activeRowCount = 0;
    updatingDropdowns = false;
    pressedAction = -1;
    previousFolderTitle[0] = '\0';
}

bool UiCrsfParameterDialogView_isVisible() {
    return overlay != nullptr &&
        !lv_obj_has_flag(overlay, LV_OBJ_FLAG_HIDDEN);
}
