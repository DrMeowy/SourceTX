#include "UiConfirmDialogView.h"

#include <stdint.h>

#include "DisplayConfig.h"
#include "UiGlobalActions.h"
#include "UiTheme.h"

namespace {

lv_obj_t *overlay = nullptr;
lv_obj_t *card = nullptr;
lv_obj_t *titleLabel = nullptr;
lv_obj_t *messageLabel = nullptr;
lv_obj_t *cancelButton = nullptr;
lv_obj_t *confirmButton = nullptr;
lv_obj_t *confirmLabel = nullptr;
UiConfirmDialogView_ActivateFn activateCallback = nullptr;
int pressedAction = -1;
bool visible = false;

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

void handleButton(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (
        code != LV_EVENT_PRESSED &&
        code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST
    ) return;
    const int action = (int)(intptr_t)lv_event_get_user_data(event);
    lv_obj_t *target = lv_event_get_current_target_obj(event);
    if (code == LV_EVENT_PRESSED) {
        pressedAction = action;
        UiTheme::styleButton(target, true, action != UI_GLOBAL_ACTION_DIALOG_CANCEL);
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        pressedAction = -1;
        UiTheme::styleButton(target, false, action != UI_GLOBAL_ACTION_DIALOG_CANCEL);
        return;
    }

    const bool activate = pressedAction == action && releaseInside(event, target);
    pressedAction = -1;
    UiTheme::styleButton(target, false, action != UI_GLOBAL_ACTION_DIALOG_CANCEL);
    if (activate && activateCallback != nullptr) activateCallback(action);
}

lv_obj_t *makeButton(lv_obj_t *parent, const char *text, int action) {
    lv_obj_t *button = UiTheme::createPanel(parent, UiTheme::button());
    UiTheme::styleButton(button, false, action != UI_GLOBAL_ACTION_DIALOG_CANCEL);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        button,
        handleButton,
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

}  // namespace

void UiConfirmDialogView_begin(lv_obj_t *parent) {
    if (parent == nullptr || overlay != nullptr) return;

    overlay = UiTheme::createPanel(parent, UiTheme::background());
    lv_obj_set_pos(overlay, 0, UI_CONTENT_Y);
    lv_obj_set_size(overlay, DISPLAY_WIDTH, DISPLAY_HEIGHT - UI_CONTENT_Y);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_90, 0);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);

    card = UiTheme::createPanel(overlay, UiTheme::surface());
    lv_obj_set_size(card, DISPLAY_CLASS_SMALL ? 142 : 392, DISPLAY_CLASS_SMALL ? 92 : 196);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, -4);
    UiTheme::styleCard(card, false);

    titleLabel = lv_label_create(card);
    lv_obj_set_style_text_font(titleLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(titleLabel, UiTheme::warning(), 0);
    lv_obj_set_width(titleLabel, DISPLAY_CLASS_SMALL ? 128 : 352);
    lv_obj_set_style_text_align(titleLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(titleLabel, LV_ALIGN_TOP_MID, 0, DISPLAY_CLASS_SMALL ? 7 : 20);

    messageLabel = lv_label_create(card);
    lv_obj_set_style_text_font(messageLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(messageLabel, UiTheme::text(), 0);
    lv_obj_set_width(messageLabel, DISPLAY_CLASS_SMALL ? 128 : 352);
    lv_obj_set_style_text_align(messageLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(messageLabel, LV_ALIGN_CENTER, 0, DISPLAY_CLASS_SMALL ? -3 : -9);

    cancelButton = makeButton(
        card,
        "CANCEL",
        UI_GLOBAL_ACTION_DIALOG_CANCEL
    );
    confirmButton = makeButton(
        card,
        "CONFIRM",
        UI_GLOBAL_ACTION_DIALOG_CONFIRM
    );
    confirmLabel = lv_obj_get_child(confirmButton, 0);

    UiConfirmDialogView_hide();
}

void UiConfirmDialogView_setActivateCallback(
    UiConfirmDialogView_ActivateFn callback
) {
    activateCallback = callback;
}

void UiConfirmDialogView_show(
    const char *title,
    const char *message,
    const char *confirmText,
    bool showCancel,
    bool danger
) {
    if (overlay == nullptr) return;
    pressedAction = -1;
    visible = true;
    lv_label_set_text(titleLabel, title == nullptr ? "CONFIRM" : title);
    lv_label_set_text(messageLabel, message == nullptr ? "" : message);
    lv_label_set_text(confirmLabel, confirmText == nullptr ? "OK" : confirmText);

    const lv_color_t emphasis = danger ? UiTheme::danger() : UiTheme::warning();
    lv_obj_set_style_border_color(card, emphasis, 0);
    lv_obj_set_style_text_color(titleLabel, emphasis, 0);
    UiTheme::setVisible(cancelButton, showCancel);

    const int buttonWidth = DISPLAY_CLASS_SMALL
        ? (showCancel ? 61 : 100)
        : (showCancel ? 166 : 220);
    const int buttonHeight = DISPLAY_CLASS_SMALL ? 20 : 48;
    lv_obj_remove_event_cb(confirmButton, handleButton);
    lv_obj_add_event_cb(
        confirmButton,
        handleButton,
        LV_EVENT_ALL,
        reinterpret_cast<void *>(
            (intptr_t)(showCancel
                ? UI_GLOBAL_ACTION_DIALOG_CONFIRM
                : UI_GLOBAL_ACTION_DIALOG_OK)
        )
    );
    if (showCancel) {
        lv_obj_set_size(cancelButton, buttonWidth, buttonHeight);
        lv_obj_align(cancelButton, LV_ALIGN_BOTTOM_LEFT, DISPLAY_CLASS_SMALL ? 7 : 22, DISPLAY_CLASS_SMALL ? -7 : -18);
        lv_obj_set_size(confirmButton, buttonWidth, buttonHeight);
        lv_obj_align(confirmButton, LV_ALIGN_BOTTOM_RIGHT, DISPLAY_CLASS_SMALL ? -7 : -22, DISPLAY_CLASS_SMALL ? -7 : -18);
    } else {
        lv_obj_set_size(confirmButton, buttonWidth, buttonHeight);
        lv_obj_align(confirmButton, LV_ALIGN_BOTTOM_MID, 0, DISPLAY_CLASS_SMALL ? -7 : -18);
    }
    UiTheme::styleButton(confirmButton, false, true);
    UiTheme::setVisible(overlay, true);
    lv_obj_move_foreground(overlay);
}

void UiConfirmDialogView_hide() {
    pressedAction = -1;
    visible = false;
    UiTheme::setVisible(overlay, false);
}

bool UiConfirmDialogView_isVisible() {
    return visible;
}
