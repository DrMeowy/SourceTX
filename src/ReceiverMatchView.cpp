#include "ReceiverMatchView.h"

#include <stdint.h>

#include "DisplayConfig.h"
#include "UiTheme.h"

namespace {

constexpr uint8_t MAX_BUTTONS = 3;

lv_obj_t *overlay = nullptr;
lv_obj_t *card = nullptr;
lv_obj_t *titleLabel = nullptr;
lv_obj_t *messageLabel = nullptr;
lv_obj_t *buttons[MAX_BUTTONS] = {nullptr};
lv_obj_t *buttonLabels[MAX_BUTTONS] = {nullptr};
int buttonActions[MAX_BUTTONS] = {-1, -1, -1};
bool buttonSuccess[MAX_BUTTONS] = {false, false, false};
bool buttonDanger[MAX_BUTTONS] = {false, false, false};
int pressedButton = -1;
bool visible = false;
ReceiverMatchView_ActivateFn activateCallback = nullptr;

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

void styleButton(uint8_t index, bool pressed) {
    if (index >= MAX_BUTTONS || buttons[index] == nullptr) return;
    UiTheme::styleButton(buttons[index], pressed, buttonSuccess[index]);
    if (buttonSuccess[index] || buttonDanger[index]) {
        const lv_color_t tone = buttonDanger[index]
            ? UiTheme::danger()
            : UiTheme::success();
        lv_obj_set_style_bg_color(buttons[index], tone, 0);
        lv_obj_set_style_border_color(buttons[index], tone, 0);
        lv_obj_set_style_text_color(buttonLabels[index], lv_color_white(), 0);
    }
}

void handleButton(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST) return;
    const int index = (int)(intptr_t)lv_event_get_user_data(event);
    if (index < 0 || index >= MAX_BUTTONS) return;

    if (code == LV_EVENT_PRESSED) {
        pressedButton = index;
        styleButton((uint8_t)index, true);
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        pressedButton = -1;
        styleButton((uint8_t)index, false);
        return;
    }

    const bool activate = pressedButton == index &&
        releaseInside(event, buttons[index]);
    pressedButton = -1;
    styleButton((uint8_t)index, false);
    if (activate && activateCallback != nullptr) {
        activateCallback(buttonActions[index]);
    }
}

}  // namespace

void ReceiverMatchView_begin(lv_obj_t *parent) {
    if (parent == nullptr || overlay != nullptr) return;

    overlay = UiTheme::createPanel(parent, UiTheme::background());
    lv_obj_set_pos(overlay, 0, 0);
    lv_obj_set_size(overlay, DisplayConfig_width(), DisplayConfig_height());
    lv_obj_set_style_bg_opa(overlay, LV_OPA_90, 0);
    lv_obj_set_style_radius(overlay, 0, 0);
    lv_obj_set_style_border_width(overlay, 0, 0);
    lv_obj_set_style_pad_all(overlay, 0, 0);
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);

    card = UiTheme::createPanel(overlay, UiTheme::surface());
    const int cardWidth = DISPLAY_CLASS_SMALL ? 150 :
        (DisplayConfig_isPortrait() ? DisplayConfig_width() - 24 : 420);
    lv_obj_set_size(card, cardWidth, DISPLAY_CLASS_SMALL ? 104 : 210);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0);
    UiTheme::styleCard(card, false);
    lv_obj_set_style_border_color(card, UiTheme::warning(), 0);

    titleLabel = lv_label_create(card);
    lv_obj_set_style_text_font(titleLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(titleLabel, UiTheme::warning(), 0);
    lv_obj_set_width(titleLabel, DISPLAY_CLASS_SMALL ? 134 : cardWidth - 40);
    lv_obj_set_style_text_align(titleLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(titleLabel, LV_ALIGN_TOP_MID, 0,
        DISPLAY_CLASS_SMALL ? 7 : 18);

    messageLabel = lv_label_create(card);
    lv_obj_set_style_text_font(messageLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(messageLabel, UiTheme::text(), 0);
    lv_obj_set_width(messageLabel, DISPLAY_CLASS_SMALL ? 134 : cardWidth - 44);
    lv_obj_set_style_text_align(messageLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(messageLabel, LV_LABEL_LONG_WRAP);
    lv_obj_align(messageLabel, LV_ALIGN_TOP_MID, 0,
        DISPLAY_CLASS_SMALL ? 28 : 60);

    for (uint8_t index = 0; index < MAX_BUTTONS; index++) {
        buttons[index] = UiTheme::createPanel(card, UiTheme::button());
        UiTheme::styleButton(buttons[index], false, false);
        lv_obj_add_flag(buttons[index], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            buttons[index],
            handleButton,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)index)
        );
        buttonLabels[index] = lv_label_create(buttons[index]);
        lv_obj_set_style_text_font(buttonLabels[index], UiTheme::bodyFont(), 0);
        lv_obj_set_style_text_color(buttonLabels[index], UiTheme::text(), 0);
        lv_obj_set_width(buttonLabels[index], DISPLAY_CLASS_SMALL ? 42 : 118);
        lv_obj_set_style_text_align(
            buttonLabels[index], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(buttonLabels[index]);
    }

    ReceiverMatchView_hide();
}

void ReceiverMatchView_setActivateCallback(
    ReceiverMatchView_ActivateFn callback
) {
    activateCallback = callback;
}

void ReceiverMatchView_show(
    const char *title,
    const char *message,
    const ReceiverMatchViewButton choices[],
    uint8_t buttonCount
) {
    if (overlay == nullptr) return;
    if (buttonCount > MAX_BUTTONS) buttonCount = MAX_BUTTONS;
    pressedButton = -1;
    visible = true;
    lv_label_set_text(titleLabel, title == nullptr ? "RECEIVER MATCH" : title);
    lv_label_set_text(messageLabel, message == nullptr ? "" : message);

    const int gap = DISPLAY_CLASS_SMALL ? 3 : 10;
    const int totalWidth = DISPLAY_CLASS_SMALL ? 136 :
        (DisplayConfig_isPortrait() ? DisplayConfig_width() - 56 : 380);
    const int buttonWidth = buttonCount > 0
        ? (totalWidth - gap * (buttonCount - 1)) / buttonCount
        : totalWidth;
    const int startX = -totalWidth / 2;
    for (uint8_t index = 0; index < MAX_BUTTONS; index++) {
        const bool show = choices != nullptr && index < buttonCount;
        UiTheme::setVisible(buttons[index], show);
        if (!show) continue;
        buttonActions[index] = choices[index].action;
        buttonSuccess[index] = choices[index].success;
        buttonDanger[index] = choices[index].danger;
        lv_label_set_text(
            buttonLabels[index],
            choices[index].label == nullptr ? "OK" : choices[index].label
        );
        lv_obj_set_size(
            buttons[index],
            buttonWidth,
            DISPLAY_CLASS_SMALL ? 24 : 50
        );
        lv_obj_align(
            buttons[index],
            LV_ALIGN_BOTTOM_MID,
            startX + buttonWidth / 2 + index * (buttonWidth + gap),
            DISPLAY_CLASS_SMALL ? -7 : -18
        );
        styleButton(index, false);
    }

    UiTheme::setVisible(overlay, true);
    lv_obj_move_foreground(overlay);
}

void ReceiverMatchView_hide() {
    pressedButton = -1;
    visible = false;
    UiTheme::setVisible(overlay, false);
}

void ReceiverMatchView_release() {
    if (overlay != nullptr) lv_obj_delete_async(overlay);
    overlay = nullptr;
    card = nullptr;
    titleLabel = nullptr;
    messageLabel = nullptr;
    for (uint8_t index = 0; index < MAX_BUTTONS; index++) {
        buttons[index] = nullptr;
        buttonLabels[index] = nullptr;
        buttonActions[index] = -1;
        buttonSuccess[index] = false;
        buttonDanger[index] = false;
    }
    pressedButton = -1;
    visible = false;
}

bool ReceiverMatchView_isVisible() {
    return visible;
}

void ReceiverMatchView_bringToFront() {
    if (visible && overlay != nullptr) lv_obj_move_foreground(overlay);
}
