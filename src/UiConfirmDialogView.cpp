#include "UiConfirmDialogView.h"

#include <stdint.h>

#include "DisplayConfig.h"
#include "UiGlobalActions.h"
#include "UiTheme.h"

namespace {

constexpr uint8_t MAX_ACTION_BUTTONS = 4;

lv_obj_t *overlay = nullptr;
lv_obj_t *card = nullptr;
lv_obj_t *titleLabel = nullptr;
lv_obj_t *messageLabel = nullptr;
lv_obj_t *cancelButton = nullptr;
lv_obj_t *cancelLabel = nullptr;
lv_obj_t *confirmButton = nullptr;
lv_obj_t *confirmLabel = nullptr;
lv_obj_t *progressBar = nullptr;
lv_obj_t *progressLabel = nullptr;
UiConfirmDialogView_ActivateFn activateCallback = nullptr;
int pressedAction = -1;
bool visible = false;
bool successConfirmTone = false;
bool dangerConfirmTone = false;
bool dangerCancelTone = false;
lv_obj_t *actionButtons[MAX_ACTION_BUTTONS] = {nullptr};
lv_obj_t *actionLabels[MAX_ACTION_BUTTONS] = {nullptr};
int actionValues[MAX_ACTION_BUTTONS] = {-1, -1, -1, -1};
bool actionSuccess[MAX_ACTION_BUTTONS] = {false};
bool actionDanger[MAX_ACTION_BUTTONS] = {false};
uint8_t actionButtonCount = 0;
int8_t selectedActionButton = -1;

int dialogCardWidth() {
    return DISPLAY_CLASS_SMALL ? 142 :
        (DisplayConfig_isPortrait() ? DisplayConfig_width() - 24 : 392);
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

void styleDialogButton(lv_obj_t *target, int action, bool pressed) {
    if (target == nullptr) return;
    const bool isCancel = action == UI_GLOBAL_ACTION_DIALOG_CANCEL;
    UiTheme::styleButton(
        target, pressed, actionButtonCount > 0 ? pressed : !isCancel);
    lv_obj_t *label = lv_obj_get_child(target, 0);
    if (label != nullptr) {
        lv_obj_set_style_text_color(label, UiTheme::text(), 0);
    }
    bool success = !isCancel && successConfirmTone;
    bool danger = (!isCancel && dangerConfirmTone) ||
        (isCancel && dangerCancelTone);
    for (uint8_t index = 0; index < actionButtonCount; index++) {
        if (actionButtons[index] != target) continue;
        success = actionSuccess[index];
        danger = actionDanger[index];
        break;
    }
    if (success || danger) {
        const lv_color_t color = danger ? UiTheme::danger() : UiTheme::success();
        lv_obj_set_style_bg_color(target, color, 0);
        lv_obj_set_style_border_color(target, color, 0);
        if (label != nullptr) {
            lv_obj_set_style_text_color(label, lv_color_white(), 0);
        }
    }
}

bool isSelectedActionButton(lv_obj_t *target) {
    return selectedActionButton >= 0 &&
        selectedActionButton < (int8_t)actionButtonCount &&
        actionButtons[selectedActionButton] == target;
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
        styleDialogButton(target, action, true);
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        pressedAction = -1;
        styleDialogButton(target, action, isSelectedActionButton(target));
        return;
    }

    const bool activate = pressedAction == action && releaseInside(event, target);
    pressedAction = -1;
    styleDialogButton(target, action, isSelectedActionButton(target));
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

void configureButton(
    lv_obj_t *button,
    lv_obj_t *label,
    const char *text,
    int action
) {
    if (button == nullptr || label == nullptr) return;
    lv_label_set_text(label, text == nullptr ? "" : text);
    lv_obj_remove_event_cb(button, handleButton);
    lv_obj_add_event_cb(
        button,
        handleButton,
        LV_EVENT_ALL,
        reinterpret_cast<void *>((intptr_t)action)
    );
}

}  // namespace

void UiConfirmDialogView_begin(lv_obj_t *parent) {
    if (parent == nullptr || overlay != nullptr) return;

    overlay = UiTheme::createPanel(parent, UiTheme::background());
    lv_obj_set_pos(overlay, 0, 0);
    lv_obj_set_size(
        overlay, DisplayConfig_width(), DisplayConfig_height());
    lv_obj_set_style_bg_opa(overlay, LV_OPA_90, 0);
    lv_obj_set_style_radius(overlay, 0, 0);
    lv_obj_set_style_border_width(overlay, 0, 0);
    lv_obj_set_style_pad_all(overlay, 0, 0);
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);

    card = UiTheme::createPanel(overlay, UiTheme::surface());
    const int cardWidth = dialogCardWidth();
    lv_obj_set_size(card, cardWidth, DISPLAY_CLASS_SMALL ? 92 : 196);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, UI_CONTENT_Y / 2 - 4);
    UiTheme::styleCard(card, false);

    titleLabel = lv_label_create(card);
    lv_obj_set_style_text_font(titleLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(titleLabel, UiTheme::warning(), 0);
    lv_obj_set_width(titleLabel,
        DISPLAY_CLASS_SMALL ? 128 : cardWidth - 40);
    lv_obj_set_style_text_align(titleLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(titleLabel, LV_ALIGN_TOP_MID, 0, DISPLAY_CLASS_SMALL ? 7 : 20);

    messageLabel = lv_label_create(card);
    lv_obj_set_style_text_font(messageLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(messageLabel, UiTheme::text(), 0);
    lv_obj_set_width(messageLabel,
        DISPLAY_CLASS_SMALL ? 128 : cardWidth - 40);
    lv_obj_set_style_text_align(messageLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(messageLabel, LV_ALIGN_CENTER, 0, DISPLAY_CLASS_SMALL ? -3 : -9);

    cancelButton = makeButton(
        card,
        "CANCEL",
        UI_GLOBAL_ACTION_DIALOG_CANCEL
    );
    cancelLabel = lv_obj_get_child(cancelButton, 0);
    confirmButton = makeButton(
        card,
        "CONFIRM",
        UI_GLOBAL_ACTION_DIALOG_CONFIRM
    );
    confirmLabel = lv_obj_get_child(confirmButton, 0);
    actionButtons[0] = cancelButton;
    actionLabels[0] = cancelLabel;
    actionButtons[1] = confirmButton;
    actionLabels[1] = confirmLabel;
    for (uint8_t index = 2; index < MAX_ACTION_BUTTONS; index++) {
        actionButtons[index] = makeButton(
            card, "", UI_GLOBAL_ACTION_DIALOG_OK);
        actionLabels[index] = lv_obj_get_child(actionButtons[index], 0);
        UiTheme::setVisible(actionButtons[index], false);
    }

    progressBar = lv_bar_create(card);
    lv_obj_set_size(progressBar,
        DISPLAY_CLASS_SMALL ? 108 : cardWidth - 60,
        DISPLAY_CLASS_SMALL ? 10 : 16);
    lv_obj_align(progressBar, LV_ALIGN_BOTTOM_MID, 0,
        DISPLAY_CLASS_SMALL ? -12 : -30);
    lv_bar_set_range(progressBar, 0, 100);
    lv_obj_set_style_bg_color(progressBar, UiTheme::track(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(progressBar, UiTheme::success(), LV_PART_INDICATOR);
    progressLabel = lv_label_create(card);
    lv_obj_set_style_text_font(progressLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(progressLabel, UiTheme::text(), 0);
    lv_obj_align(progressLabel, LV_ALIGN_BOTTOM_MID, 0,
        DISPLAY_CLASS_SMALL ? -24 : -52);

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
    lv_label_set_text(cancelLabel, "CANCEL");
    lv_obj_set_style_text_color(confirmLabel, UiTheme::text(), 0);
    lv_obj_set_style_text_color(cancelLabel, UiTheme::text(), 0);
    successConfirmTone = false;
    dangerConfirmTone = false;
    dangerCancelTone = false;
    actionButtonCount = 0;
    selectedActionButton = -1;
    for (uint8_t index = 2; index < MAX_ACTION_BUTTONS; index++) {
        UiTheme::setVisible(actionButtons[index], false);
    }
    UiTheme::setVisible(progressBar, false);
    UiTheme::setVisible(progressLabel, false);

    const int cardWidth = dialogCardWidth();
    lv_obj_set_size(card, cardWidth, DISPLAY_CLASS_SMALL ? 92 : 196);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, UI_CONTENT_Y / 2 - 4);
    lv_obj_align(titleLabel, LV_ALIGN_TOP_MID, 0,
        DISPLAY_CLASS_SMALL ? 7 : 20);
    lv_obj_align(messageLabel, LV_ALIGN_CENTER, 0,
        DISPLAY_CLASS_SMALL ? -3 : -9);

    const lv_color_t emphasis = danger ? UiTheme::danger() : UiTheme::warning();
    lv_obj_set_style_border_color(card, emphasis, 0);
    lv_obj_set_style_text_color(titleLabel, emphasis, 0);
    UiTheme::setVisible(cancelButton, showCancel);
    UiTheme::setVisible(confirmButton, true);

    const int buttonWidth = DISPLAY_CLASS_SMALL
        ? (showCancel ? 61 : 100)
        : (showCancel ? (cardWidth - 60) / 2 :
            (cardWidth < 260 ? cardWidth - 44 : 220));
    const int buttonHeight = DISPLAY_CLASS_SMALL ? 20 : 48;
    configureButton(
        cancelButton, cancelLabel, "CANCEL",
        UI_GLOBAL_ACTION_DIALOG_CANCEL);
    configureButton(
        confirmButton, confirmLabel,
        confirmText == nullptr ? "OK" : confirmText,
        showCancel ? UI_GLOBAL_ACTION_DIALOG_CONFIRM :
            UI_GLOBAL_ACTION_DIALOG_OK);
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
    UiTheme::styleButton(cancelButton, false, false);
    lv_obj_move_foreground(cancelButton);
    lv_obj_move_foreground(confirmButton);
    UiTheme::setVisible(overlay, true);
    lv_obj_move_foreground(overlay);
}

void UiConfirmDialogView_showChoices(
    const char *title,
    const char *message,
    const char *confirmText,
    const char *cancelText,
    bool confirmSuccess,
    bool confirmDanger,
    bool cancelDanger
) {
    UiConfirmDialogView_show(
        title,
        message,
        confirmText,
        true,
        false
    );
    successConfirmTone = confirmSuccess;
    dangerConfirmTone = confirmDanger;
    dangerCancelTone = cancelDanger;
    lv_label_set_text(cancelLabel, cancelText == nullptr ? "CANCEL" : cancelText);
    styleDialogButton(
        confirmButton,
        UI_GLOBAL_ACTION_DIALOG_CONFIRM,
        false
    );
    styleDialogButton(
        cancelButton,
        UI_GLOBAL_ACTION_DIALOG_CANCEL,
        false
    );
}

void UiConfirmDialogView_showActionList(
    const char *title,
    const char *message,
    const UiConfirmDialogAction actions[],
    uint8_t count,
    uint8_t selectedAction
) {
    if (overlay == nullptr) return;
    if (count > MAX_ACTION_BUTTONS) count = MAX_ACTION_BUTTONS;
    pressedAction = -1;
    visible = true;
    successConfirmTone = false;
    dangerConfirmTone = false;
    dangerCancelTone = false;
    actionButtonCount = count;
    selectedActionButton = count > 0
        ? (int8_t)(selectedAction < count ? selectedAction : 0)
        : -1;

    const int cardWidth = dialogCardWidth();
    const int cardHeight = DISPLAY_CLASS_SMALL ? 118 : 276;
    const int buttonHeight = DISPLAY_CLASS_SMALL ? 18 : 38;
    const int buttonGap = DISPLAY_CLASS_SMALL ? 3 : 7;
    const int buttonWidth = cardWidth - (DISPLAY_CLASS_SMALL ? 12 : 44);
    const int firstButtonY = DISPLAY_CLASS_SMALL ? 31 : 76;
    lv_obj_set_size(card, cardWidth, cardHeight);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, UI_CONTENT_Y / 2 - 4);
    lv_label_set_text(titleLabel, title == nullptr ? "CHOOSE ACTION" : title);
    lv_label_set_text(messageLabel, message == nullptr ? "" : message);
    lv_obj_set_style_border_color(card, UiTheme::warning(), 0);
    lv_obj_set_style_text_color(titleLabel, UiTheme::warning(), 0);
    lv_obj_align(titleLabel, LV_ALIGN_TOP_MID, 0,
        DISPLAY_CLASS_SMALL ? 5 : 16);
    lv_obj_align(messageLabel, LV_ALIGN_TOP_MID, 0,
        DISPLAY_CLASS_SMALL ? 18 : 47);
    UiTheme::setVisible(progressBar, false);
    UiTheme::setVisible(progressLabel, false);

    for (uint8_t index = 0; index < MAX_ACTION_BUTTONS; index++) {
        const bool show = actions != nullptr && index < count;
        UiTheme::setVisible(actionButtons[index], show);
        if (!show) continue;
        actionValues[index] = actions[index].action;
        actionSuccess[index] = actions[index].success;
        actionDanger[index] = actions[index].danger;
        configureButton(
            actionButtons[index], actionLabels[index],
            actions[index].label, actions[index].action);
        lv_obj_set_size(actionButtons[index], buttonWidth, buttonHeight);
        lv_obj_set_pos(
            actionButtons[index],
            (cardWidth - buttonWidth) / 2,
            firstButtonY + index * (buttonHeight + buttonGap));
        styleDialogButton(
            actionButtons[index],
            actionValues[index],
            index == (uint8_t)selectedActionButton);
        lv_obj_move_foreground(actionButtons[index]);
    }
    UiTheme::setVisible(overlay, true);
    lv_obj_move_foreground(overlay);
}

void UiConfirmDialogView_showStatus(
    const char *title,
    const char *message,
    int progressPercent
) {
    if (overlay == nullptr) return;
    pressedAction = -1;
    visible = true;
    successConfirmTone = false;
    dangerConfirmTone = false;
    dangerCancelTone = false;
    actionButtonCount = 0;
    selectedActionButton = -1;
    lv_label_set_text(titleLabel, title == nullptr ? "SOFTWARE UPDATE" : title);
    lv_label_set_text(messageLabel, message == nullptr ? "" : message);
    lv_obj_set_style_border_color(card, UiTheme::accent(), 0);
    lv_obj_set_style_text_color(titleLabel, UiTheme::accentSoft(), 0);
    UiTheme::setVisible(cancelButton, false);
    UiTheme::setVisible(confirmButton, false);
    for (uint8_t index = 2; index < MAX_ACTION_BUTTONS; index++) {
        UiTheme::setVisible(actionButtons[index], false);
    }
    const bool showProgress = progressPercent >= 0;
    UiTheme::setVisible(progressBar, showProgress);
    UiTheme::setVisible(progressLabel, showProgress);
    if (showProgress) {
        if (progressPercent > 100) progressPercent = 100;
        lv_bar_set_value(progressBar, progressPercent, LV_ANIM_OFF);
        lv_label_set_text_fmt(progressLabel, "%d%%", progressPercent);
    }
    UiTheme::setVisible(overlay, true);
    lv_obj_move_foreground(overlay);
}

void UiConfirmDialogView_hide() {
    pressedAction = -1;
    selectedActionButton = -1;
    visible = false;
    UiTheme::setVisible(overlay, false);
}

bool UiConfirmDialogView_isVisible() {
    return visible;
}

void UiConfirmDialogView_release() {
    if (overlay != nullptr) lv_obj_delete_async(overlay);
    overlay = nullptr;
    card = nullptr;
    titleLabel = nullptr;
    messageLabel = nullptr;
    cancelButton = nullptr;
    cancelLabel = nullptr;
    confirmButton = nullptr;
    confirmLabel = nullptr;
    progressBar = nullptr;
    progressLabel = nullptr;
    pressedAction = -1;
    visible = false;
    successConfirmTone = false;
    dangerConfirmTone = false;
    dangerCancelTone = false;
    actionButtonCount = 0;
    selectedActionButton = -1;
    for (uint8_t index = 0; index < MAX_ACTION_BUTTONS; index++) {
        actionButtons[index] = nullptr;
        actionLabels[index] = nullptr;
        actionValues[index] = -1;
        actionSuccess[index] = false;
        actionDanger[index] = false;
    }
}
