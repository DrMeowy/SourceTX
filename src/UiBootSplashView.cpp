#include "UiBootSplashView.h"

#include "DisplayConfig.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_20);
LV_FONT_DECLARE(lv_font_montserrat_36);

namespace {

constexpr char PRODUCT_TEXT[] = "SourceTX";
constexpr uint8_t LETTER_COUNT = sizeof(PRODUCT_TEXT) - 1;
constexpr uint16_t LETTER_FADE_MS = 220;
constexpr uint16_t LETTER_STAGGER_MS = 145;

lv_obj_t *overlay = nullptr;
lv_obj_t *letters[LETTER_COUNT] = {nullptr};
bool visible = false;

void setTextOpacity(void *object, int32_t value) {
    lv_obj_set_style_text_opa(
        static_cast<lv_obj_t *>(object),
        (lv_opa_t)value,
        0
    );
}

}  // namespace

void UiBootSplashView_begin(lv_obj_t *parent) {
    if (parent == nullptr || overlay != nullptr) return;

    overlay = lv_obj_create(parent);
    lv_obj_remove_style_all(overlay);
    lv_obj_set_pos(overlay, 0, 0);
    lv_obj_set_size(overlay, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    lv_obj_set_style_bg_color(overlay, UiTheme::background(), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_column(overlay, DISPLAY_CLASS_SMALL ? 1 : 6, 0);
    lv_obj_set_flex_flow(overlay, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(
        overlay,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );

    for (uint8_t index = 0; index < LETTER_COUNT; index++) {
        char letter[2] = {PRODUCT_TEXT[index], '\0'};
        letters[index] = lv_label_create(overlay);
        lv_label_set_text(letters[index], letter);
        lv_obj_set_style_text_font(
            letters[index],
            DISPLAY_CLASS_SMALL ? &lv_font_montserrat_20 : &lv_font_montserrat_36,
            0
        );
        lv_obj_set_style_text_color(letters[index], UiTheme::text(), 0);
        lv_obj_set_style_text_opa(letters[index], LV_OPA_TRANSP, 0);
    }
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_HIDDEN);
}

void UiBootSplashView_show() {
    if (overlay == nullptr) return;
    visible = true;
    lv_obj_remove_flag(overlay, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(overlay);

    for (uint8_t index = 0; index < LETTER_COUNT; index++) {
        lv_obj_set_style_text_opa(letters[index], LV_OPA_TRANSP, 0);
        lv_anim_delete(letters[index], setTextOpacity);
        lv_anim_t animation;
        lv_anim_init(&animation);
        lv_anim_set_var(&animation, letters[index]);
        lv_anim_set_exec_cb(&animation, setTextOpacity);
        lv_anim_set_values(&animation, LV_OPA_TRANSP, LV_OPA_COVER);
        lv_anim_set_duration(&animation, LETTER_FADE_MS);
        lv_anim_set_delay(&animation, index * LETTER_STAGGER_MS);
        lv_anim_set_path_cb(&animation, lv_anim_path_ease_in_out);
        lv_anim_start(&animation);
    }
}

void UiBootSplashView_hide() {
    visible = false;
    if (overlay != nullptr) lv_obj_add_flag(overlay, LV_OBJ_FLAG_HIDDEN);
}

bool UiBootSplashView_isVisible() {
    return visible;
}
