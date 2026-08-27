#include "UiCrsfCommandView.h"

#include "DisplayConfig.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_20);

namespace {

lv_obj_t *container = nullptr;
lv_obj_t *dialogCard = nullptr;
lv_obj_t *commandLabel = nullptr;
lv_obj_t *detailLabel = nullptr;
lv_obj_t *stateLabel = nullptr;
lv_obj_t *closeButton = nullptr;
lv_obj_t *closeLabel = nullptr;
lv_obj_t *actionButton = nullptr;
lv_obj_t *actionLabel = nullptr;
lv_obj_t *progressBar = nullptr;
bool actionHeld = false;
bool cancelPressed = false;
bool cancelRequested = false;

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

void handleAction(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) actionHeld = true;
    else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        actionHeld = false;
    }
}

void handleClose(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        cancelPressed = true;
        UiTheme::styleButton(closeButton, true, true);
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        cancelPressed = false;
        UiTheme::styleButton(closeButton, false, true);
        return;
    }
    if (code != LV_EVENT_RELEASED) return;
    const bool activate = cancelPressed && releaseInside(event, closeButton);
    cancelPressed = false;
    UiTheme::styleButton(closeButton, false, true);
    if (activate) cancelRequested = true;
}

lv_obj_t *card(lv_obj_t *parent, int x, int y, int width, int height) {
    lv_obj_t *object = UiTheme::createPanel(parent, UiTheme::surface());
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, height);
    UiTheme::styleCard(object, false);
    return object;
}

}  // namespace

void UiCrsfCommandView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;
    container = UiTheme::createPanel(parent, UiTheme::background());
    lv_obj_set_pos(container, 0, 0);
    lv_obj_set_size(container, DisplayConfig_width(), DisplayConfig_height());
    lv_obj_set_style_bg_color(container, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(container, LV_OPA_70, 0);
    lv_obj_set_style_border_width(container, 0, 0);
    lv_obj_add_flag(container, LV_OBJ_FLAG_CLICKABLE);

    // Guarded command layout uses one large hold-to-send action.
    const int dialogWidth = DISPLAY_CLASS_SMALL
        ? DisplayConfig_width() - 8
        : (DisplayConfig_width() - 32 < 420
            ? DisplayConfig_width() - 32 : 420);
    const int dialogHeight = DISPLAY_CLASS_SMALL ? 130 : 170;
    const int margin = DISPLAY_CLASS_SMALL ? 5 : 10;
    const int width = dialogWidth - margin * 2;
    dialogCard = card(container, 0, 0, dialogWidth, dialogHeight);
    lv_obj_align(dialogCard, LV_ALIGN_CENTER, 0, -2);
    lv_obj_set_style_bg_color(dialogCard, UiTheme::surface(), 0);
    lv_obj_set_style_border_color(dialogCard, UiTheme::border(), 0);
    lv_obj_set_style_border_width(dialogCard, 1, 0);

    commandLabel = lv_label_create(dialogCard);
    lv_obj_set_style_text_font(commandLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(commandLabel, UiTheme::text(), 0);
    lv_obj_set_width(commandLabel, width - 88);
    lv_label_set_long_mode(commandLabel, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(commandLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(commandLabel, LV_ALIGN_TOP_MID, 0,
        DISPLAY_CLASS_SMALL ? 7 : 12);

    detailLabel = lv_label_create(dialogCard);
    lv_obj_set_style_text_font(detailLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(detailLabel, UiTheme::muted(), 0);
    lv_obj_set_width(detailLabel, width - 24);
    lv_label_set_long_mode(detailLabel, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(detailLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(detailLabel, LV_ALIGN_TOP_MID, 0,
        DISPLAY_CLASS_SMALL ? 30 : 57);

    stateLabel = lv_label_create(dialogCard);
    lv_obj_set_style_text_font(stateLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(stateLabel, UiTheme::accentSoft(), 0);
    lv_obj_set_width(stateLabel, width - 24);
    lv_obj_set_style_text_align(stateLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(stateLabel, LV_ALIGN_TOP_MID, 0,
        DISPLAY_CLASS_SMALL ? 45 : 37);

    closeButton = card(dialogCard, 0, 0,
        DISPLAY_CLASS_SMALL ? 50 : 68,
        DISPLAY_CLASS_SMALL ? 22 : 30);
    UiTheme::styleButton(closeButton, false, true);
    lv_obj_add_flag(closeButton, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(closeButton, handleClose, LV_EVENT_ALL, nullptr);
    lv_obj_align(closeButton, LV_ALIGN_TOP_RIGHT,
        DISPLAY_CLASS_SMALL ? -5 : -10,
        DISPLAY_CLASS_SMALL ? 5 : 8);

    closeLabel = lv_label_create(closeButton);
    lv_obj_set_style_text_font(closeLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(closeLabel, UiTheme::text(), 0);
    lv_label_set_text(closeLabel, "CLOSE");
    lv_obj_center(closeLabel);

    const int buttonY = dialogHeight - (DISPLAY_CLASS_SMALL ? 29 : 52);
    const int buttonHeight = DISPLAY_CLASS_SMALL ? 24 : 42;
    const int actionX = margin;
    const int actionWidth = width;

    actionButton = card(
        dialogCard,
        actionX,
        buttonY,
        actionWidth,
        buttonHeight
    );
    lv_obj_add_flag(actionButton, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(actionButton, handleAction, LV_EVENT_PRESSED, nullptr);
    lv_obj_add_event_cb(actionButton, handleAction, LV_EVENT_RELEASED, nullptr);
    lv_obj_add_event_cb(actionButton, handleAction, LV_EVENT_PRESS_LOST, nullptr);

    progressBar = lv_bar_create(actionButton);
    lv_obj_set_size(
        progressBar,
        actionWidth - 8,
        DISPLAY_CLASS_SMALL ? 3 : 5
    );
    lv_obj_align(progressBar, LV_ALIGN_BOTTOM_MID, 0, -2);
    lv_bar_set_range(progressBar, 0, 100);
    lv_obj_set_style_bg_color(progressBar, UiTheme::track(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(progressBar, UiTheme::success(), LV_PART_INDICATOR);

    actionLabel = lv_label_create(actionButton);
    lv_obj_set_style_text_font(actionLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(actionLabel, UiTheme::text(), 0);
    lv_obj_align(actionLabel, LV_ALIGN_TOP_MID, 0,
        DISPLAY_CLASS_SMALL ? 2 : 7);
    UiCrsfCommandView_hide();
}

void UiCrsfCommandView_show(
    const char *commandName,
    const char *stateText,
    const char *detailText,
    const char *actionText,
    uint8_t holdProgress,
    bool danger
) {
    if (container == nullptr) return;
    lv_label_set_text(commandLabel, commandName == nullptr ? "COMMAND" : commandName);
    lv_label_set_text(detailLabel, detailText == nullptr ? "" : detailText);
    lv_label_set_text(stateLabel, stateText == nullptr ? "" : stateText);
    UiTheme::setVisible(
        detailLabel, detailText != nullptr && detailText[0] != '\0');
    UiTheme::setVisible(
        stateLabel, stateText != nullptr && stateText[0] != '\0');
    lv_label_set_text(actionLabel, actionText == nullptr ? "" : actionText);
    lv_bar_set_value(progressBar, holdProgress > 100 ? 100 : holdProgress, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(
        actionButton,
        danger ? UiTheme::danger() : UiTheme::accent(),
        0
    );
    lv_obj_set_style_border_color(
        actionButton,
        danger ? UiTheme::warning() : UiTheme::accentSoft(),
        0
    );
    UiTheme::setVisible(container, true);
    lv_obj_move_foreground(container);
}

void UiCrsfCommandView_hide() {
    actionHeld = false;
    cancelPressed = false;
    cancelRequested = false;
    UiTheme::setVisible(container, false);
}

void UiCrsfCommandView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
    dialogCard = nullptr;
    commandLabel = nullptr;
    detailLabel = nullptr;
    stateLabel = nullptr;
    closeButton = nullptr;
    closeLabel = nullptr;
    actionButton = nullptr;
    actionLabel = nullptr;
    progressBar = nullptr;
    actionHeld = false;
    cancelPressed = false;
    cancelRequested = false;
}

bool UiCrsfCommandView_isActionHeld() {
    return actionHeld;
}

bool UiCrsfCommandView_consumeCancelRequested() {
    const bool requested = cancelRequested;
    cancelRequested = false;
    return requested;
}
