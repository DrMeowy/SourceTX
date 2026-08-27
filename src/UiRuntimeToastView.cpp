#include "UiRuntimeToastView.h"

#include <Arduino.h>

#include "DisplayConfig.h"
#include "UiTheme.h"

namespace {

constexpr uint32_t VISIBLE_MS = 1800;
lv_obj_t *card = nullptr;
lv_obj_t *titleLabel = nullptr;
lv_obj_t *detailLabel = nullptr;
uint32_t hideAtMs = 0;

}  // namespace

void UiRuntimeToastView_begin(lv_obj_t *parent) {
    if (parent == nullptr || card != nullptr) return;
    card = UiTheme::createPanel(parent, UiTheme::surface());
    lv_obj_set_size(card, DISPLAY_CLASS_SMALL ? 118 : 220,
        DISPLAY_CLASS_SMALL ? 42 : 66);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_90, 0);
    lv_obj_set_style_radius(card, UiTheme::cardRadius(), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, UiTheme::accent(), 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_CLICKABLE);

    titleLabel = lv_label_create(card);
    lv_obj_set_style_text_font(titleLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(titleLabel, UiTheme::muted(), 0);
    lv_obj_align(titleLabel, LV_ALIGN_TOP_MID, 0,
        DISPLAY_CLASS_SMALL ? 4 : 9);

    detailLabel = lv_label_create(card);
    lv_obj_set_style_text_font(detailLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(detailLabel, UiTheme::text(), 0);
    lv_obj_align(detailLabel, LV_ALIGN_BOTTOM_MID, 0,
        DISPLAY_CLASS_SMALL ? -4 : -8);
    UiRuntimeToastView_hide();
}

void UiRuntimeToastView_show(const char *title, const char *detail) {
    if (card == nullptr) return;
    lv_obj_set_style_bg_color(card, UiTheme::surface(), 0);
    lv_obj_set_style_border_color(card, UiTheme::accent(), 0);
    lv_obj_set_style_text_color(titleLabel, UiTheme::muted(), 0);
    lv_obj_set_style_text_color(detailLabel, UiTheme::text(), 0);
    lv_label_set_text(titleLabel, title != nullptr ? title : "");
    lv_label_set_text(detailLabel, detail != nullptr ? detail : "");
    hideAtMs = millis() + VISIBLE_MS;
    UiTheme::setVisible(card, true);
    lv_obj_move_foreground(card);
}

void UiRuntimeToastView_update() {
    if (card == nullptr || hideAtMs == 0) return;
    if ((int32_t)(millis() - hideAtMs) >= 0) UiRuntimeToastView_hide();
}

void UiRuntimeToastView_hide() {
    hideAtMs = 0;
    UiTheme::setVisible(card, false);
}

void UiRuntimeToastView_release() {
    if (card != nullptr) lv_obj_delete(card);
    card = nullptr;
    titleLabel = nullptr;
    detailLabel = nullptr;
    hideAtMs = 0;
}
