#include "UiModelRenameView.h"

#include <stdio.h>
#include <string.h>

#include "DisplayConfig.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_14);
LV_FONT_DECLARE(lv_font_montserrat_20);

namespace {

constexpr int MODEL_KEY_COUNT = 43;
constexpr int PASSWORD_KEY_COUNT = 43;
constexpr int SYMBOL_KEY_COUNT = 35;
constexpr int KEYBOARD_SHIFT = 810;
constexpr int KEYBOARD_SYMBOLS = 811;
constexpr int KEYBOARD_ALPHA = 812;

lv_obj_t *container = nullptr;
lv_obj_t *modelLabel = nullptr;
lv_obj_t *nameLabel = nullptr;
lv_obj_t *countLabel = nullptr;
lv_obj_t *keyboard = nullptr;
UiModelRenameView_ActivateFn activateCallback = nullptr;

const char *const modelKeyMap[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "\n",
    "A", "S", "D", "F", "G", "H", "J", "K", "L", "\n",
    "-", "Z", "X", "C", "V", "B", "N", "M", "_", LV_SYMBOL_BACKSPACE, "\n",
    "CLEAR", LV_SYMBOL_LEFT, "SPACE", LV_SYMBOL_RIGHT,
    ""
};

const int modelKeyActions[MODEL_KEY_COUNT] = {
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

const char *const passwordLowerMap[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
    "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "\n",
    "a", "s", "d", "f", "g", "h", "j", "k", "l", "\n",
    "SHIFT", "z", "x", "c", "v", "b", "n", "m", LV_SYMBOL_BACKSPACE, "\n",
    "SYM", "CLEAR", LV_SYMBOL_LEFT, "SPACE", LV_SYMBOL_RIGHT,
    ""
};

const char *const passwordUpperMap[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "\n",
    "A", "S", "D", "F", "G", "H", "J", "K", "L", "\n",
    "shift", "Z", "X", "C", "V", "B", "N", "M", LV_SYMBOL_BACKSPACE, "\n",
    "SYM", "CLEAR", LV_SYMBOL_LEFT, "SPACE", LV_SYMBOL_RIGHT,
    ""
};

const int passwordLowerActions[PASSWORD_KEY_COUNT] = {
    '1', '2', '3', '4', '5', '6', '7', '8', '9', '0',
    'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p',
    'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l',
    KEYBOARD_SHIFT, 'z', 'x', 'c', 'v', 'b', 'n', 'm',
    UI_MODEL_RENAME_BACKSPACE,
    KEYBOARD_SYMBOLS, UI_MODEL_RENAME_CLEAR,
    UI_MODEL_RENAME_CURSOR_LEFT, ' ', UI_MODEL_RENAME_CURSOR_RIGHT
};

const int passwordUpperActions[PASSWORD_KEY_COUNT] = {
    '1', '2', '3', '4', '5', '6', '7', '8', '9', '0',
    'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P',
    'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L',
    KEYBOARD_SHIFT, 'Z', 'X', 'C', 'V', 'B', 'N', 'M',
    UI_MODEL_RENAME_BACKSPACE,
    KEYBOARD_SYMBOLS, UI_MODEL_RENAME_CLEAR,
    UI_MODEL_RENAME_CURSOR_LEFT, ' ', UI_MODEL_RENAME_CURSOR_RIGHT
};

const char *const passwordSymbolMap[] = {
    "!", "@", "#", "$", "%", "^", "&", "*", "(", ")", "\n",
    "-", "_", "=", "+", "[", "]", "{", "}", "\\", "|", "\n",
    ";", ":", "'", "\"", ",", ".", "<", ">", "?", "\n",
    "ABC", LV_SYMBOL_BACKSPACE, "\n",
    "CLEAR", LV_SYMBOL_LEFT, "SPACE", LV_SYMBOL_RIGHT,
    ""
};

const int passwordSymbolActions[SYMBOL_KEY_COUNT] = {
    '!', '@', '#', '$', '%', '^', '&', '*', '(', ')',
    '-', '_', '=', '+', '[', ']', '{', '}', '\\', '|',
    ';', ':', '\'', '"', ',', '.', '<', '>', '?',
    KEYBOARD_ALPHA, UI_MODEL_RENAME_BACKSPACE,
    UI_MODEL_RENAME_CLEAR, UI_MODEL_RENAME_CURSOR_LEFT, ' ',
    UI_MODEL_RENAME_CURSOR_RIGHT
};

enum KeyboardLayout : uint8_t {
    KEYBOARD_MODEL = 0,
    KEYBOARD_PASSWORD_LOWER,
    KEYBOARD_PASSWORD_UPPER,
    KEYBOARD_PASSWORD_SYMBOLS
};

KeyboardLayout layout = KEYBOARD_MODEL;
bool showingPassword = false;

void applyKeyboardLayout(KeyboardLayout next) {
    layout = next;
    if (layout == KEYBOARD_MODEL) {
        lv_buttonmatrix_set_map(keyboard, modelKeyMap);
        lv_buttonmatrix_set_button_width(keyboard, 39, 2);
        lv_buttonmatrix_set_button_width(keyboard, 40, 1);
        lv_buttonmatrix_set_button_width(keyboard, 41, 6);
        lv_buttonmatrix_set_button_width(keyboard, 42, 1);
    } else if (layout == KEYBOARD_PASSWORD_SYMBOLS) {
        lv_buttonmatrix_set_map(keyboard, passwordSymbolMap);
        lv_buttonmatrix_set_button_width(keyboard, 31, 2);
        lv_buttonmatrix_set_button_width(keyboard, 32, 1);
        lv_buttonmatrix_set_button_width(keyboard, 33, 5);
        lv_buttonmatrix_set_button_width(keyboard, 34, 1);
    } else {
        lv_buttonmatrix_set_map(
            keyboard,
            layout == KEYBOARD_PASSWORD_UPPER
                ? passwordUpperMap
                : passwordLowerMap
        );
        lv_buttonmatrix_set_button_width(keyboard, 38, 2);
        lv_buttonmatrix_set_button_width(keyboard, 39, 2);
        lv_buttonmatrix_set_button_width(keyboard, 40, 1);
        lv_buttonmatrix_set_button_width(keyboard, 41, 5);
        lv_buttonmatrix_set_button_width(keyboard, 42, 1);
    }
}

void handleKeyboard(lv_event_t *event) {
    if (
        lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED ||
        activateCallback == nullptr
    ) return;
    const uint32_t key = lv_buttonmatrix_get_selected_button(keyboard);
    if (key == LV_BUTTONMATRIX_BUTTON_NONE) return;
    const int *actions = modelKeyActions;
    int count = MODEL_KEY_COUNT;
    if (layout == KEYBOARD_PASSWORD_LOWER) {
        actions = passwordLowerActions;
        count = PASSWORD_KEY_COUNT;
    } else if (layout == KEYBOARD_PASSWORD_UPPER) {
        actions = passwordUpperActions;
        count = PASSWORD_KEY_COUNT;
    } else if (layout == KEYBOARD_PASSWORD_SYMBOLS) {
        actions = passwordSymbolActions;
        count = SYMBOL_KEY_COUNT;
    }
    if ((int)key >= count) return;
    const int action = actions[key];
    if (action == KEYBOARD_SHIFT) {
        applyKeyboardLayout(
            layout == KEYBOARD_PASSWORD_UPPER
                ? KEYBOARD_PASSWORD_LOWER
                : KEYBOARD_PASSWORD_UPPER
        );
        return;
    }
    if (action == KEYBOARD_SYMBOLS) {
        applyKeyboardLayout(KEYBOARD_PASSWORD_SYMBOLS);
        return;
    }
    if (action == KEYBOARD_ALPHA) {
        applyKeyboardLayout(KEYBOARD_PASSWORD_LOWER);
        return;
    }
    activateCallback(action);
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
    lv_buttonmatrix_set_map(keyboard, modelKeyMap);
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
    applyKeyboardLayout(KEYBOARD_MODEL);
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
    char context[20];
    snprintf(context, sizeof(context), "MODEL %02u", modelIndex);
    UiModelRenameView_showText(
        context,
        fieldName,
        name,
        cursor,
        maximumLength,
        false
    );
}

void UiModelRenameView_showText(
    const char *context,
    const char *fieldName,
    const char *name,
    uint8_t cursor,
    uint8_t maximumLength,
    bool passwordMode
) {
    if (container == nullptr) return;
    const char *safeName = name != nullptr ? name : "";
    const size_t length = strnlen(safeName, maximumLength);
    if (cursor > length) cursor = (uint8_t)length;

    if (passwordMode != showingPassword) {
        showingPassword = passwordMode;
        applyKeyboardLayout(
            passwordMode ? KEYBOARD_PASSWORD_LOWER : KEYBOARD_MODEL
        );
    }

    char displayName[72];
    const size_t prefix = cursor < sizeof(displayName) - 2
        ? cursor
        : sizeof(displayName) - 2;
    if (passwordMode) memset(displayName, '*', prefix);
    else memcpy(displayName, safeName, prefix);
    displayName[prefix] = '|';
    if (passwordMode) {
        const size_t suffix = min(
            length - cursor,
            sizeof(displayName) - prefix - 2
        );
        memset(&displayName[prefix + 1], '*', suffix);
        displayName[prefix + 1 + suffix] = '\0';
    } else {
        snprintf(
            &displayName[prefix + 1],
            sizeof(displayName) - prefix - 1,
            "%s",
            &safeName[cursor]
        );
    }

    lv_label_set_text_fmt(
        modelLabel,
        "%s  /  %s",
        context != nullptr ? context : "TEXT ENTRY",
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
