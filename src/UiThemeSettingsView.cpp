#include "UiThemeSettingsView.h"

#include <stdint.h>

#include "DisplayConfig.h"
#include "UiTheme.h"

namespace {

lv_obj_t *container = nullptr;
lv_obj_t *subtitleLabel = nullptr;
lv_obj_t *cards[2] = {nullptr, nullptr};
lv_obj_t *labels[2] = {nullptr, nullptr};
lv_obj_t *dropdowns[2] = {nullptr, nullptr};
UiThemeSettingsView_ActivateFn activateCallback = nullptr;
UiThemeSettingsView_FocusFn focusCallback = nullptr;
bool updating = false;
bool touchActive = false;
int touchRow = -1;
int physicalSelectedRow = 0;

void closeDropdowns() {
    for (lv_obj_t *dropdown : dropdowns) {
        if (dropdown != nullptr) lv_dropdown_close(dropdown);
    }
}

void handleBackgroundPress(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_PRESSED) closeDropdowns();
}

void refreshCardHighlights() {
    const int highlightedRow = touchActive ? touchRow : physicalSelectedRow;
    for (int row = 0; row < 2; row++) {
        const bool selected = highlightedRow == row;
        UiTheme::styleCard(cards[row], selected);
    }
}

void handleDropdownEvent(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    const intptr_t row = (intptr_t)lv_event_get_user_data(event);
    if (row < 0 || row > 1) return;

    if (code == LV_EVENT_PRESSED) {
        touchActive = true;
        touchRow = (int)row;
        physicalSelectedRow = (int)row;
        refreshCardHighlights();
        if (focusCallback != nullptr) focusCallback((int)row);
        return;
    }
    if (
        code == LV_EVENT_RELEASED ||
        code == LV_EVENT_PRESS_LOST ||
        code == LV_EVENT_CANCEL
    ) {
        touchActive = false;
        touchRow = -1;
        refreshCardHighlights();
        return;
    }
    if (
        code != LV_EVENT_VALUE_CHANGED ||
        updating ||
        activateCallback == nullptr
    ) {
        return;
    }
    const uint16_t selected = lv_dropdown_get_selected(dropdowns[row]);
    activateCallback(
        (row == 0 ? UI_THEME_ACTION_MODE_BASE : UI_THEME_ACTION_ACCENT_BASE) +
        selected
    );
}

}  // namespace

void UiThemeSettingsView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(
        container,
        DisplayConfig_width(),
        DisplayConfig_height() - UI_CONTENT_Y
    );
    lv_obj_add_flag(container, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        container, handleBackgroundPress, LV_EVENT_PRESSED, nullptr);

    subtitleLabel = lv_label_create(container);
    lv_obj_set_style_text_font(subtitleLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(subtitleLabel, UiTheme::muted(), 0);
    lv_obj_align(subtitleLabel, LV_ALIGN_TOP_RIGHT, -8, 7);
    lv_label_set_text(subtitleLabel, "LIVE PREVIEW");

    const char *rowNames[2] = {"THEME", "UI COLORS"};
    const char *options[2] = {
        "Dark\nLight",
        "Blue\nPurple\nTeal\nOrange\nRed\nPink\nCyan\nGreen\nYellow\nMint\nAmber\nCrimson\nIndigo\nViolet\nSlate\nRose\nEmerald"
    };

    for (int row = 0; row < 2; row++) {
        cards[row] = UiTheme::createPanel(container, UiTheme::surface());
        lv_obj_set_pos(cards[row], 8, 36 + row * 78);
        lv_obj_set_size(cards[row], DisplayConfig_width() - 16, 70);
        UiTheme::styleCard(cards[row], false);

        labels[row] = lv_label_create(cards[row]);
        lv_obj_set_style_text_font(labels[row], UiTheme::titleFont(), 0);
        lv_obj_set_style_text_color(labels[row], UiTheme::text(), 0);
        lv_label_set_text(labels[row], rowNames[row]);
        lv_obj_align(labels[row], LV_ALIGN_LEFT_MID, 16, 0);

        dropdowns[row] = lv_dropdown_create(cards[row]);
        lv_dropdown_set_options(dropdowns[row], options[row]);
        lv_dropdown_set_symbol(dropdowns[row], LV_SYMBOL_DOWN);
        lv_obj_set_size(dropdowns[row], 190, 46);
        lv_obj_align(dropdowns[row], LV_ALIGN_RIGHT_MID, -10, 0);
        lv_obj_set_style_bg_color(dropdowns[row], UiTheme::button(), 0);
        lv_obj_set_style_text_color(dropdowns[row], UiTheme::text(), 0);
        lv_obj_set_style_text_font(dropdowns[row], UiTheme::bodyFont(), 0);
        lv_obj_set_style_border_width(dropdowns[row], 1, 0);
        lv_obj_set_style_border_color(dropdowns[row], UiTheme::border(), 0);
        lv_obj_set_style_radius(dropdowns[row], UiTheme::innerRadius(), 0);
        lv_obj_set_style_border_color(
            dropdowns[row], UiTheme::accentSoft(), LV_STATE_FOCUSED
        );

        // Override LVGL's default orange primary color on the detached list.
        // The currently selected option now follows the SourceTX accent.
        lv_obj_t *list = lv_dropdown_get_list(dropdowns[row]);
        lv_obj_clear_flag(list, LV_OBJ_FLAG_SCROLL_ELASTIC);
        lv_obj_set_style_bg_color(list, UiTheme::surface(), 0);
        lv_obj_set_style_text_color(list, UiTheme::text(), 0);
        lv_obj_set_style_text_font(list, UiTheme::bodyFont(), 0);
        lv_obj_set_style_border_width(list, 1, 0);
        lv_obj_set_style_border_color(list, UiTheme::border(), 0);
        lv_obj_set_style_radius(list, UiTheme::cardRadius(), 0);
        lv_obj_set_style_bg_color(
            list, UiTheme::surfaceSelected(), LV_PART_SELECTED
        );
        lv_obj_set_style_text_color(
            list, UiTheme::text(), LV_PART_SELECTED
        );
        lv_obj_set_style_bg_color(
            list,
            UiTheme::accent(),
            (lv_style_selector_t)(
                (uint32_t)LV_PART_SELECTED | (uint32_t)LV_STATE_CHECKED
            )
        );
        lv_obj_set_style_text_color(
            list,
            lv_color_white(),
            (lv_style_selector_t)(
                (uint32_t)LV_PART_SELECTED | (uint32_t)LV_STATE_CHECKED
            )
        );
        lv_obj_set_style_bg_color(
            list,
            UiTheme::accentSoft(),
            (lv_style_selector_t)(
                (uint32_t)LV_PART_SELECTED | (uint32_t)LV_STATE_PRESSED
            )
        );
        lv_obj_add_event_cb(
            dropdowns[row],
            handleDropdownEvent,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)row)
        );
    }

    UiThemeSettingsView_hide();
}

void UiThemeSettingsView_setActivateCallback(
    UiThemeSettingsView_ActivateFn callback
) {
    activateCallback = callback;
}

void UiThemeSettingsView_setFocusCallback(
    UiThemeSettingsView_FocusFn callback
) {
    focusCallback = callback;
}

void UiThemeSettingsView_show(
    UiThemeMode mode,
    UiAccentColor accent,
    int selectedRow
) {
    if (container == nullptr) return;
    physicalSelectedRow = selectedRow;
    touchActive = false;
    touchRow = -1;
    updating = true;
    lv_dropdown_set_selected(dropdowns[0], mode == UI_THEME_LIGHT ? 1 : 0);
    lv_dropdown_set_selected(
        dropdowns[1],
        accent < UI_ACCENT_COUNT ? (uint16_t)accent : 0
    );
    updating = false;

    refreshCardHighlights();
    UiTheme::setVisible(container, true);
}

void UiThemeSettingsView_hide() {
    if (container == nullptr ||
        lv_obj_has_flag(container, LV_OBJ_FLAG_HIDDEN)) return;
    closeDropdowns();
    UiTheme::setVisible(container, false);
}

void UiThemeSettingsView_release() {
    if (container != nullptr) {
        closeDropdowns();
        lv_obj_delete_async(container);
    }
    container = nullptr;
    subtitleLabel = nullptr;
    for (int row = 0; row < 2; row++) {
        cards[row] = nullptr;
        labels[row] = nullptr;
        dropdowns[row] = nullptr;
    }
    updating = false;
    touchActive = false;
    touchRow = -1;
    physicalSelectedRow = 0;
}
