#include "UiBootSplashView.h"

#include "SourceTxLogoFont.h"

#include "DisplayConfig.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_20);

namespace {

constexpr char PRODUCT_TEXT[] = "SourceTX";
constexpr uint8_t LETTER_COUNT = sizeof(PRODUCT_TEXT) - 1;
// Let the animation occupy most of the normal two-second splash interval. The dashboard still controls the
// actual screen duration, so these longer transitions improve fluidity without extending normal boot time.
constexpr uint16_t LETTER_FADE_MS = 1900;
constexpr uint16_t LETTER_STAGGER_MS = 60;
constexpr uint16_t REVEAL_DURATION_MS =
    (LETTER_COUNT - 1) * LETTER_STAGGER_MS + LETTER_FADE_MS;
constexpr uint16_t ANIMATION_FRAME_MARGIN_MS = 16;
constexpr uint16_t ANIMATION_DURATION_MS = REVEAL_DURATION_MS +
    ANIMATION_FRAME_MARGIN_MS;

lv_obj_t *overlay = nullptr;
lv_obj_t *letters[LETTER_COUNT] = {nullptr};
lv_timer_t *revealTimer = nullptr;
uint8_t nextLetter = 0;
bool visible = false;
uint32_t revealStartedMs = 0;

void setTextOpacity(void *object, int32_t value) {
    lv_obj_set_style_text_opa(
        static_cast<lv_obj_t *>(object),
        (lv_opa_t)value,
        0
    );
}

void stopRevealTimer() {
    if (revealTimer == nullptr) return;
    lv_timer_delete(revealTimer);
    revealTimer = nullptr;
}

void revealLetter(uint8_t index) {
    if (index >= LETTER_COUNT || letters[index] == nullptr) return;
    lv_anim_delete(letters[index], setTextOpacity);
    lv_anim_t animation;
    lv_anim_init(&animation);
    lv_anim_set_var(&animation, letters[index]);
    lv_anim_set_exec_cb(&animation, setTextOpacity);
    lv_anim_set_values(&animation, LV_OPA_TRANSP, LV_OPA_COVER);
    lv_anim_set_duration(&animation, LETTER_FADE_MS);
    lv_anim_set_path_cb(&animation, lv_anim_path_ease_in_out);
    lv_anim_start(&animation);
}

void revealNextLetter(lv_timer_t *) {
    if (!visible || nextLetter >= LETTER_COUNT) {
        stopRevealTimer();
        return;
    }
    revealLetter(nextLetter++);
    if (nextLetter >= LETTER_COUNT) stopRevealTimer();
}

}  // namespace

void UiBootSplashView_begin(lv_obj_t *parent) {
    if (parent == nullptr || overlay != nullptr) return;

    overlay = lv_obj_create(parent);
    lv_obj_remove_style_all(overlay);
    lv_obj_set_pos(overlay, 0, 0);
    lv_obj_set_size(
        overlay, DisplayConfig_width(), DisplayConfig_height());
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
            DISPLAY_CLASS_SMALL ? &lv_font_montserrat_20 : &sourceTxLogoFont36,
            0
        );
        lv_obj_set_style_text_color(letters[index], UiTheme::text(), 0);
        lv_obj_set_style_text_opa(letters[index], LV_OPA_TRANSP, 0);
    }
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_HIDDEN);
}

void UiBootSplashView_show() {
    if (overlay == nullptr) return;
    if (visible) {
        lv_obj_move_foreground(overlay);
        return;
    }
    visible = true;
    revealStartedMs = millis();
    lv_obj_remove_flag(overlay, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(overlay);

    stopRevealTimer();
    for (uint8_t index = 0; index < LETTER_COUNT; index++) {
        lv_obj_set_style_text_opa(letters[index], LV_OPA_TRANSP, 0);
        lv_anim_delete(letters[index], setTextOpacity);
    }
    // Start exactly one animation at a time. Delayed animations all catch up together when startup briefly
    // blocks LVGL, which made several letters appear in one jump on real hardware.
    nextLetter = 0;
    revealLetter(nextLetter++);
    revealTimer = lv_timer_create(
        revealNextLetter,
        LETTER_STAGGER_MS,
        nullptr
    );
}

void UiBootSplashView_raise() {
    if (overlay == nullptr || !visible) return;
    lv_obj_move_foreground(overlay);
}

void UiBootSplashView_hide() {
    visible = false;
    revealStartedMs = 0;
    stopRevealTimer();
    for (uint8_t index = 0; index < LETTER_COUNT; index++) {
        if (letters[index] != nullptr) {
            lv_anim_delete(letters[index], setTextOpacity);
        }
    }
    if (overlay != nullptr) lv_obj_add_flag(overlay, LV_OBJ_FLAG_HIDDEN);
}

bool UiBootSplashView_isVisible() {
    return visible;
}

bool UiBootSplashView_animationComplete() {
    return visible && revealStartedMs != 0 &&
        (uint32_t)(millis() - revealStartedMs) >= ANIMATION_DURATION_MS;
}

uint16_t UiBootSplashView_animationDurationMs() {
    return ANIMATION_DURATION_MS;
}

void UiBootSplashView_release() {
    stopRevealTimer();
    if (overlay != nullptr) lv_obj_delete(overlay);
    overlay = nullptr;
    memset(letters, 0, sizeof(letters));
    visible = false;
    nextLetter = 0;
}
