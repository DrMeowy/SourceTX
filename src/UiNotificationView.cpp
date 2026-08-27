#include "UiNotificationView.h"

#include <stdio.h>

#include "Debug.h"
#include "DisplayConfig.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_20);

namespace {

lv_obj_t *overlay = nullptr;
lv_obj_t *card = nullptr;
lv_obj_t *titleLabel = nullptr;
lv_obj_t *countLabel = nullptr;
lv_obj_t *messageLabel = nullptr;
lv_obj_t *okButton = nullptr;
UiNotificationView_ActivateFn activateCallback = nullptr;
bool visible = false;

void handleOk(lv_event_t *event) {
    if (
        lv_event_get_code(event) == LV_EVENT_CLICKED &&
        activateCallback != nullptr
    ) {
        activateCallback(UI_NOTIFICATION_ACTION_OK);
    }
}

}  // namespace

void UiNotificationView_begin(lv_obj_t *parent) {
    if (parent == nullptr || overlay != nullptr) return;
    DEBUG_PRINTF("[UI] Building notification view, heap %lu\n",
        (unsigned long)ESP.getFreeHeap());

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

    const int margin = DISPLAY_CLASS_SMALL ? 7 : 40;
    card = UiTheme::createPanel(overlay, UiTheme::surface());
    lv_obj_set_pos(
        card,
        margin,
        UI_CONTENT_Y + (DISPLAY_CLASS_SMALL ? 7 : 25)
    );
    lv_obj_set_size(
        card,
        DisplayConfig_width() - margin * 2,
        DisplayConfig_contentHeight() - (DISPLAY_CLASS_SMALL ? 14 : 50)
    );
    UiTheme::styleCard(card, false);

    titleLabel = lv_label_create(card);
    lv_obj_set_style_text_font(
        titleLabel,
        UiTheme::titleFont(),
        0
    );
    lv_obj_set_style_text_color(titleLabel, UiTheme::warning(), 0);
    lv_obj_align(titleLabel, LV_ALIGN_TOP_LEFT,
        DISPLAY_CLASS_SMALL ? 6 : 18, DISPLAY_CLASS_SMALL ? 5 : 16);

    countLabel = lv_label_create(card);
    lv_obj_set_style_text_font(countLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(countLabel, UiTheme::muted(), 0);
    lv_obj_align(countLabel, LV_ALIGN_TOP_RIGHT,
        DISPLAY_CLASS_SMALL ? -6 : -18, DISPLAY_CLASS_SMALL ? 5 : 20);

    messageLabel = lv_label_create(card);
    lv_obj_set_style_text_font(messageLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(messageLabel, UiTheme::text(), 0);
    lv_obj_set_style_text_align(messageLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(messageLabel,
        DisplayConfig_width() - margin * 2 - 12);
    lv_obj_align(messageLabel, LV_ALIGN_CENTER, 0,
        DISPLAY_CLASS_SMALL ? -4 : -10);

    okButton = UiTheme::createPanel(card, UiTheme::button());
    lv_obj_set_size(okButton,
        DISPLAY_CLASS_SMALL ? 62 : 180,
        DISPLAY_CLASS_SMALL ? 18 : 48);
    lv_obj_align(okButton, LV_ALIGN_BOTTOM_MID, 0,
        DISPLAY_CLASS_SMALL ? -4 : -14);
    lv_obj_set_style_radius(okButton, UiTheme::innerRadius(), 0);
    lv_obj_set_style_border_width(okButton, 1, 0);
    lv_obj_set_style_border_color(okButton, UiTheme::warning(), 0);
    lv_obj_add_flag(okButton, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(okButton, handleOk, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *okLabel = lv_label_create(okButton);
    lv_obj_set_style_text_font(okLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(okLabel, UiTheme::text(), 0);
    lv_label_set_text(okLabel, "OK");
    lv_obj_center(okLabel);

    visible = false;
    UiTheme::setVisible(overlay, false);
    DEBUG_PRINTF("[UI] Notification view ready, heap %lu\n",
        (unsigned long)ESP.getFreeHeap());
}

void UiNotificationView_setActivateCallback(
    UiNotificationView_ActivateFn callback
) {
    activateCallback = callback;
}

void UiNotificationView_update(const AlertSnapshot &alert) {
    if (overlay == nullptr) return;
    visible = alert.visible;
    UiTheme::setVisible(overlay, visible);
    if (!visible) return;
    lv_obj_move_foreground(overlay);

    lv_color_t color = UiTheme::accentSoft();
    if (alert.severity == ALERT_SEVERITY_WARNING) color = UiTheme::warning();
    if (alert.severity == ALERT_SEVERITY_CRITICAL) color = UiTheme::danger();
    lv_obj_set_style_bg_color(card, UiTheme::surface(), 0);
    lv_obj_set_style_border_color(
        card,
        color,
        0
    );
    lv_obj_set_style_text_color(titleLabel, color, 0);
    lv_obj_set_style_border_color(okButton, color, 0);
    lv_label_set_text(titleLabel, alert.title);
    lv_label_set_text(messageLabel, alert.message);
    lv_label_set_text_fmt(countLabel, "1/%u", alert.remainingCount);
}

bool UiNotificationView_isVisible() {
    return visible;
}

void UiNotificationView_release() {
    if (overlay != nullptr) lv_obj_delete(overlay);
    overlay = nullptr;
    card = nullptr;
    titleLabel = nullptr;
    countLabel = nullptr;
    messageLabel = nullptr;
    okButton = nullptr;
    visible = false;
}
