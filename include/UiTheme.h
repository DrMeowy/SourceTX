#ifndef UI_THEME_H
#define UI_THEME_H

#include <lvgl.h>

#include "DisplayConfig.h"
#include "Types.h"

// Shared visual language for every transmitter screen. Keep colors and responsive geometry here so button
// navigation and the future touch layer remain recognisably the same product.
namespace UiTheme {

void configure(UiThemeMode mode, UiAccentColor accent = UI_ACCENT_BLUE);
UiThemeMode mode();
UiAccentColor accentColor();
bool isLight();

lv_color_t background();
lv_color_t backgroundBottom();
lv_color_t header();
lv_color_t surface();
lv_color_t surfaceSelected();
lv_color_t button();
lv_color_t accent();
lv_color_t accentSoft();
lv_color_t border();
lv_color_t track();
lv_color_t success();
lv_color_t warning();
lv_color_t danger();
lv_color_t coral();
lv_color_t muted();
lv_color_t text();

const lv_font_t *bodyFont();
const lv_font_t *titleFont();
const lv_font_t *heroFont();

// Rewrites the small set of legacy LVGL recolor tags used by text-only pages
// so they remain legible against the Light palette.
void formatRecolorText(const char *input, char *output, size_t outputSize);

// The dashboard is the SourceTX visual reference: 8 px outer margins, compact
// 7 px cards and restrained spacing on the 480x320 display.
constexpr int screenMargin() { return DISPLAY_CLASS_SMALL ? 4 : 8; }
constexpr int cardRadius() { return DISPLAY_CLASS_SMALL ? 4 : 7; }
constexpr int innerRadius() { return DISPLAY_CLASS_SMALL ? 2 : 3; }
constexpr int cardGap() { return DISPLAY_CLASS_SMALL ? 3 : 6; }
constexpr int accentWidth() { return DISPLAY_CLASS_SMALL ? 3 : 5; }

void styleScreen(lv_obj_t *obj);
void styleCard(lv_obj_t *obj, bool selected = false);
void styleButton(
    lv_obj_t *obj,
    bool selected = false,
    bool primary = false
);
void styleScreenTitle(lv_obj_t *label);
void styleScreenSubtitle(lv_obj_t *label);

inline void setVisible(lv_obj_t *obj, bool visible) {
    if (obj == nullptr) return;
    const bool hidden = lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN);
    if (visible && hidden) {
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else if (!visible && !hidden) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

inline lv_obj_t *createPanel(lv_obj_t *parent, lv_color_t color) {
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_set_style_bg_color(obj, color, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

}  // namespace UiTheme

#endif
