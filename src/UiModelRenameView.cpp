#include "UiModelRenameView.h"

#include <stdio.h>
#include <string.h>

#include "DisplayConfig.h"
#include "UiGlobalActions.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_14);
LV_FONT_DECLARE(lv_font_montserrat_20);

namespace {

constexpr int MODEL_KEY_COUNT = 44;
constexpr int PASSWORD_KEY_COUNT = 43;
constexpr int SYMBOL_KEY_COUNT = 36;
constexpr int KEYBOARD_SHIFT = 810;
constexpr int KEYBOARD_SYMBOLS = 811;
constexpr int KEYBOARD_ALPHA = 812;

lv_obj_t *container = nullptr;
lv_obj_t *modelLabel = nullptr;
lv_obj_t *nameLabel = nullptr;
lv_obj_t *countLabel = nullptr;
lv_obj_t *passwordToggle = nullptr;
lv_obj_t *passwordToggleLabel = nullptr;
lv_obj_t *keyboard = nullptr;
UiModelRenameView_ActivateFn activateCallback = nullptr;

const char *const modelKeyMap[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "\n",
    "A", "S", "D", "F", "G", "H", "J", "K", "L", "\n",
    "-", "Z", "X", "C", "V", "B", "N", "M", "_", LV_SYMBOL_BACKSPACE, "\n",
    "SYM", LV_SYMBOL_LEFT, "SPACE", LV_SYMBOL_RIGHT, "DONE",
    ""
};

const int modelKeyActions[MODEL_KEY_COUNT] = {
    '1', '2', '3', '4', '5', '6', '7', '8', '9', '0',
    'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P',
    'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L',
    '-', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '_',
    UI_MODEL_RENAME_BACKSPACE,
    KEYBOARD_SYMBOLS,
    UI_MODEL_RENAME_CURSOR_LEFT,
    ' ',
    UI_MODEL_RENAME_CURSOR_RIGHT,
    UI_GLOBAL_ACTION_SAVE
};

const char *const passwordLowerMap[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
    "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "\n",
    "a", "s", "d", "f", "g", "h", "j", "k", "l", "\n",
    "SHIFT", "z", "x", "c", "v", "b", "n", "m", LV_SYMBOL_BACKSPACE, "\n",
    "SYM", LV_SYMBOL_LEFT, "SPACE", LV_SYMBOL_RIGHT, "DONE",
    ""
};

const char *const passwordUpperMap[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "\n",
    "A", "S", "D", "F", "G", "H", "J", "K", "L", "\n",
    "shift", "Z", "X", "C", "V", "B", "N", "M", LV_SYMBOL_BACKSPACE, "\n",
    "SYM", LV_SYMBOL_LEFT, "SPACE", LV_SYMBOL_RIGHT, "DONE",
    ""
};

const int passwordLowerActions[PASSWORD_KEY_COUNT] = {
    '1', '2', '3', '4', '5', '6', '7', '8', '9', '0',
    'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p',
    'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l',
    KEYBOARD_SHIFT, 'z', 'x', 'c', 'v', 'b', 'n', 'm',
    UI_MODEL_RENAME_BACKSPACE,
    KEYBOARD_SYMBOLS, UI_MODEL_RENAME_CURSOR_LEFT, ' ',
    UI_MODEL_RENAME_CURSOR_RIGHT, UI_GLOBAL_ACTION_SAVE
};

const int passwordUpperActions[PASSWORD_KEY_COUNT] = {
    '1', '2', '3', '4', '5', '6', '7', '8', '9', '0',
    'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P',
    'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L',
    KEYBOARD_SHIFT, 'Z', 'X', 'C', 'V', 'B', 'N', 'M',
    UI_MODEL_RENAME_BACKSPACE,
    KEYBOARD_SYMBOLS, UI_MODEL_RENAME_CURSOR_LEFT, ' ',
    UI_MODEL_RENAME_CURSOR_RIGHT, UI_GLOBAL_ACTION_SAVE
};

const char *const passwordSymbolMap[] = {
    "!", "@", "#", "$", "%", "^", "&", "*", "(", ")", "\n",
    "-", "_", "=", "+", "[", "]", "{", "}", "\\", "|", "\n",
    ";", ":", "'", "\"", ",", ".", "<", ">", "?", "/", "\n",
    "ABC", LV_SYMBOL_BACKSPACE, "\n",
    LV_SYMBOL_LEFT, "SPACE", LV_SYMBOL_RIGHT, "DONE",
    ""
};

const int passwordSymbolActions[SYMBOL_KEY_COUNT] = {
    '!', '@', '#', '$', '%', '^', '&', '*', '(', ')',
    '-', '_', '=', '+', '[', ']', '{', '}', '\\', '|',
    ';', ':', '\'', '"', ',', '.', '<', '>', '?', '/',
    KEYBOARD_ALPHA, UI_MODEL_RENAME_BACKSPACE,
    UI_MODEL_RENAME_CURSOR_LEFT, ' ', UI_MODEL_RENAME_CURSOR_RIGHT,
    UI_GLOBAL_ACTION_SAVE
};

enum KeyboardLayout : uint8_t {
    KEYBOARD_MODEL = 0,
    KEYBOARD_PASSWORD_LOWER,
    KEYBOARD_PASSWORD_UPPER,
    KEYBOARD_SYMBOL_LAYOUT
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
        lv_buttonmatrix_set_button_width(keyboard, 43, 2);
    } else if (layout == KEYBOARD_SYMBOL_LAYOUT) {
        lv_buttonmatrix_set_map(keyboard, passwordSymbolMap);
        lv_buttonmatrix_set_button_width(keyboard, 30, 2);
        lv_buttonmatrix_set_button_width(keyboard, 31, 1);
        lv_buttonmatrix_set_button_width(keyboard, 32, 1);
        lv_buttonmatrix_set_button_width(keyboard, 33, 6);
        lv_buttonmatrix_set_button_width(keyboard, 34, 1);
        lv_buttonmatrix_set_button_width(keyboard, 35, 2);
    } else {
        lv_buttonmatrix_set_map(
            keyboard,
            layout == KEYBOARD_PASSWORD_UPPER
                ? passwordUpperMap
                : passwordLowerMap
        );
        lv_buttonmatrix_set_button_width(keyboard, 38, 2);
        lv_buttonmatrix_set_button_width(keyboard, 39, 1);
        lv_buttonmatrix_set_button_width(keyboard, 40, 6);
        lv_buttonmatrix_set_button_width(keyboard, 41, 1);
        lv_buttonmatrix_set_button_width(keyboard, 42, 2);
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
    } else if (layout == KEYBOARD_SYMBOL_LAYOUT) {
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
        applyKeyboardLayout(KEYBOARD_SYMBOL_LAYOUT);
        return;
    }
    if (action == KEYBOARD_ALPHA) {
        applyKeyboardLayout(showingPassword ? KEYBOARD_PASSWORD_LOWER : KEYBOARD_MODEL);
        return;
    }
    activateCallback(action);
}

void handlePasswordToggle(lv_event_t *event) {
    if (
        lv_event_get_code(event) == LV_EVENT_RELEASED &&
        activateCallback != nullptr
    ) {
        activateCallback(UI_MODEL_RENAME_TOGGLE_PASSWORD);
    }
}

}  // namespace

void UiModelRenameView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DisplayConfig_width(),
        DisplayConfig_contentHeight());

    lv_obj_t *nameCard = UiTheme::createPanel(container, UiTheme::surfaceSelected());
    lv_obj_set_pos(nameCard, 8, 5);
    lv_obj_set_size(nameCard, DisplayConfig_width() - 16, 42);
    UiTheme::styleCard(nameCard, true);

    modelLabel = lv_label_create(nameCard);
    lv_obj_set_style_text_font(modelLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(modelLabel, UiTheme::muted(), 0);
    lv_obj_align(modelLabel, LV_ALIGN_LEFT_MID, 12, -10);

    nameLabel = lv_label_create(nameCard);
    lv_obj_set_style_text_font(nameLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(nameLabel, UiTheme::text(), 0);
    lv_obj_set_width(nameLabel, DisplayConfig_width() - 150);
    lv_label_set_long_mode(nameLabel, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(nameLabel, LV_ALIGN_LEFT_MID, 12, 9);

    countLabel = lv_label_create(nameCard);
    lv_obj_set_style_text_font(countLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(countLabel, UiTheme::success(), 0);
    lv_obj_align(countLabel, LV_ALIGN_RIGHT_MID, -48, 8);

    passwordToggle = UiTheme::createPanel(nameCard, UiTheme::surfaceSelected());
    lv_obj_set_size(passwordToggle, 34, 34);
    lv_obj_align(passwordToggle, LV_ALIGN_RIGHT_MID, -7, 0);
    lv_obj_set_style_radius(passwordToggle, UiTheme::innerRadius(), 0);
    lv_obj_add_flag(passwordToggle, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        passwordToggle,
        handlePasswordToggle,
        LV_EVENT_RELEASED,
        nullptr
    );
    passwordToggleLabel = lv_label_create(passwordToggle);
    lv_obj_set_style_text_font(passwordToggleLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(passwordToggleLabel, UiTheme::text(), 0);
    lv_obj_center(passwordToggleLabel);

    keyboard = lv_buttonmatrix_create(container);
    lv_obj_set_pos(keyboard, 10, 58);
    lv_obj_set_size(keyboard, DisplayConfig_width() - 20,
        DisplayConfig_contentHeight() - 64);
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
    uint8_t maximumLength,
    bool selectAll
) {
    char context[20];
    snprintf(context, sizeof(context), "MODEL %02u", modelIndex);
    UiModelRenameView_showText(
        context,
        fieldName,
        name,
        cursor,
        maximumLength,
        false,
        false,
        selectAll
    );
}

void UiModelRenameView_showText(
    const char *context,
    const char *fieldName,
    const char *name,
    uint8_t cursor,
    uint8_t maximumLength,
    bool passwordMode,
    bool revealPassword,
    bool selectAll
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
    if (selectAll) {
        if (passwordMode && !revealPassword) {
            const size_t shown = min(length, sizeof(displayName) - 1);
            memset(displayName, '*', shown);
            displayName[shown] = '\0';
        } else {
            snprintf(displayName, sizeof(displayName), "%s", safeName);
        }
    } else {
        const size_t prefix = cursor < sizeof(displayName) - 2
            ? cursor
            : sizeof(displayName) - 2;
        if (passwordMode && !revealPassword) memset(displayName, '*', prefix);
        else memcpy(displayName, safeName, prefix);
        displayName[prefix] = '|';
        if (passwordMode && !revealPassword) {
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
    }

    lv_label_set_text_fmt(
        modelLabel,
        "%s  /  %s",
        context != nullptr ? context : "TEXT ENTRY",
        fieldName != nullptr ? fieldName : "TEXT"
    );
    lv_label_set_text(nameLabel, displayName);
    lv_obj_set_style_bg_color(nameLabel, UiTheme::accent(), 0);
    lv_obj_set_style_bg_opa(nameLabel, selectAll ? LV_OPA_50 : LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(nameLabel, 3, 0);
    lv_obj_align(countLabel, LV_ALIGN_RIGHT_MID, passwordMode ? -48 : -12, 8);
    lv_label_set_text_fmt(
        countLabel, "%u/%u", (unsigned)length, (unsigned)maximumLength
    );
    UiTheme::setVisible(passwordToggle, passwordMode);
    if (passwordMode) {
        lv_label_set_text(
            passwordToggleLabel,
            revealPassword ? LV_SYMBOL_EYE_CLOSE : LV_SYMBOL_EYE_OPEN
        );
    }
    UiTheme::setVisible(container, true);
}

void UiModelRenameView_hide() {
    UiTheme::setVisible(container, false);
}

void UiModelRenameView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
}
