#include "UiModelRenameView.h"

#include <stdio.h>
#include <string.h>

#include "DisplayConfig.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_14);
LV_FONT_DECLARE(lv_font_montserrat_20);

namespace {

constexpr int KEY_COUNT = 43;

lv_obj_t *container = nullptr;
lv_obj_t *modelLabel = nullptr;
lv_obj_t *nameLabel = nullptr;
lv_obj_t *countLabel = nullptr;
lv_obj_t *keyboard = nullptr;
UiModelRenameView_ActivateFn activateCallback = nullptr;

const char *const keyMap[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "\n",
    "A", "S", "D", "F", "G", "H", "J", "K", "L", "\n",
    "-", "Z", "X", "C", "V", "B", "N", "M", "_", LV_SYMBOL_BACKSPACE, "\n",
    "CLEAR", LV_SYMBOL_LEFT, "SPACE", LV_SYMBOL_RIGHT,
    ""
};

const int keyActions[KEY_COUNT] = {
    '1', '2', '3', '4', '5', '6', '7', '8', '9', '0',
    'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P',
    'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L',
    '-', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '_',
    UI_MODEL_RENAME_BACKSPACE,
    UI_MODEL_RENAME_CLEAR,
    UI_MODEL_RENAME_CURSOR_LEFT,
    ' ',
    UI_MODEL_RENAME_CURSOR_RIGHT
};

void handleKeyboard(lv_event_t *event) {
    if (
        lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED ||
        activateCallback == nullptr
    ) return;
    const uint32_t key = lv_buttonmatrix_get_selected_button(keyboard);
    if (key == LV_BUTTONMATRIX_BUTTON_NONE || key >= KEY_COUNT) return;
    activateCallback(keyActions[key]);
}

}  // namespace

void UiModelRenameView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DISPLAY_WIDTH, UI_CONTENT_HEIGHT);

    lv_obj_t *nameCard = UiTheme::createPanel(container, UiTheme::surfaceSelected());
    lv_obj_set_pos(nameCard, 8, 5);
    lv_obj_set_size(nameCard, DISPLAY_WIDTH - 16, 42);
    UiTheme::styleCard(nameCard, true);

    modelLabel = lv_label_create(nameCard);
    lv_obj_set_style_text_font(modelLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(modelLabel, UiTheme::muted(), 0);
    lv_obj_align(modelLabel, LV_ALIGN_LEFT_MID, 12, -10);

    nameLabel = lv_label_create(nameCard);
    lv_obj_set_style_text_font(nameLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(nameLabel, UiTheme::text(), 0);
    lv_obj_set_width(nameLabel, DISPLAY_WIDTH - 150);
    lv_label_set_long_mode(nameLabel, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(nameLabel, LV_ALIGN_LEFT_MID, 12, 9);

    countLabel = lv_label_create(nameCard);
    lv_obj_set_style_text_font(countLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(countLabel, UiTheme::success(), 0);
    lv_obj_align(countLabel, LV_ALIGN_RIGHT_MID, -12, 8);

    keyboard = lv_buttonmatrix_create(container);
    lv_obj_set_pos(keyboard, 10, 50);
    lv_obj_set_size(keyboard, DISPLAY_WIDTH - 20, UI_CONTENT_HEIGHT - 56);
    lv_buttonmatrix_set_map(keyboard, keyMap);
    lv_obj_set_style_bg_opa(keyboard, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(keyboard, 0, 0);
    lv_obj_set_style_pad_all(keyboard, 0, 0);
    lv_obj_set_style_pad_row(keyboard, 4, 0);
    lv_obj_set_style_pad_column(keyboard, 4, 0);
    lv_obj_set_style_bg_color(keyboard, UiTheme::button(), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(
        keyboard, UiTheme::accent(),
        (lv_style_selector_t)(
            (uint32_t)LV_PART_ITEMS | (uint32_t)LV_STATE_PRESSED
        )
    );
    lv_obj_set_style_border_width(keyboard, 1, LV_PART_ITEMS);
    lv_obj_set_style_border_color(keyboard, UiTheme::border(), LV_PART_ITEMS);
    lv_obj_set_style_radius(keyboard, UiTheme::innerRadius(), LV_PART_ITEMS);
    lv_obj_set_style_text_font(keyboard, &lv_font_montserrat_14, LV_PART_ITEMS);
    lv_obj_set_style_text_color(keyboard, UiTheme::text(), LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(keyboard, 0, LV_PART_ITEMS);

    // The final row follows phone-keyboard proportions: utility keys stay
    // compact while Space receives most of the width.
    lv_buttonmatrix_set_button_width(keyboard, 39, 2);
    lv_buttonmatrix_set_button_width(keyboard, 40, 1);
    lv_buttonmatrix_set_button_width(keyboard, 41, 6);
    lv_buttonmatrix_set_button_width(keyboard, 42, 1);
    for (uint32_t key = 0; key < 39; key++) {
        lv_buttonmatrix_set_button_ctrl(
            keyboard, key, LV_BUTTONMATRIX_CTRL_POPOVER
        );
    }
    lv_obj_add_event_cb(keyboard, handleKeyboard, LV_EVENT_VALUE_CHANGED, nullptr);

    UiModelRenameView_hide();
}

void UiModelRenameView_setActivateCallback(
    UiModelRenameView_ActivateFn callback
) {
    activateCallback = callback;
}

void UiModelRenameView_show(
    uint8_t modelIndex,
    const char *fieldName,
    const char *name,
    uint8_t cursor,
    uint8_t maximumLength
) {
    if (container == nullptr) return;
    const char *safeName = name != nullptr ? name : "";
    const size_t length = strnlen(safeName, maximumLength);
    if (cursor > length) cursor = (uint8_t)length;

    char displayName[32];
    const size_t prefix = cursor < sizeof(displayName) - 2
        ? cursor
        : sizeof(displayName) - 2;
    memcpy(displayName, safeName, prefix);
    displayName[prefix] = '|';
    snprintf(
        &displayName[prefix + 1],
        sizeof(displayName) - prefix - 1,
        "%s",
        &safeName[cursor]
    );

    lv_label_set_text_fmt(
        modelLabel,
        "MODEL %02u  /  %s",
        modelIndex,
        fieldName != nullptr ? fieldName : "TEXT"
    );
    lv_label_set_text(nameLabel, displayName);
    lv_label_set_text_fmt(
        countLabel, "%u/%u", (unsigned)length, (unsigned)maximumLength
    );
    UiTheme::setVisible(container, true);
}

void UiModelRenameView_hide() {
    UiTheme::setVisible(container, false);
}
