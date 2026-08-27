#include "UiTheme.h"

#include <stdio.h>
#include <string.h>

namespace UiTheme {

namespace {

UiThemeMode activeMode = UI_THEME_DARK;
UiAccentColor activeAccent = UI_ACCENT_BLUE;

}  // namespace

void configure(UiThemeMode modeValue, UiAccentColor accentValue) {
    // Only the two fully implemented palettes are accepted. Light retains its
    // historical stored value in Types.h, so existing settings remain valid.
    activeMode = modeValue == UI_THEME_LIGHT ? UI_THEME_LIGHT : UI_THEME_DARK;
    activeAccent = accentValue < UI_ACCENT_COUNT
        ? accentValue
        : UI_ACCENT_BLUE;
}

UiThemeMode mode() {
    return activeMode;
}

UiAccentColor accentColor() {
    return activeAccent;
}

bool isLight() {
    return activeMode == UI_THEME_LIGHT;
}

lv_color_t background()      { return lv_color_hex(isLight() ? 0xF4F6F8 : 0x131416); }
lv_color_t backgroundBottom(){ return lv_color_hex(isLight() ? 0xE9EDF2 : 0x101113); }
lv_color_t header()          { return lv_color_hex(isLight() ? 0xF8FAFC : 0x000000); }
lv_color_t surface()         { return lv_color_hex(isLight() ? 0xFFFFFF : 0x1C1D1F); }
lv_color_t surfaceSelected() {
    // Use a light accent tint to retain text contrast.
    return lv_color_mix(
        accent(),
        surface(),
        isLight() ? LV_OPA_20 : LV_OPA_30
    );
}
lv_color_t button()          { return lv_color_hex(isLight() ? 0xE5E9EF : 0x363739); }

lv_color_t accent() {
    static const uint32_t dark[] = {
        0x3B82F6, 0x7C5CFC, 0x14B8A6, 0xF59E0B, 0xEF476F,
        0xEC4899, 0x06B6D4, 0x22C55E, 0xEAB308, 0x10B981,
        0xF59E0B, 0xE11D48, 0x6366F1, 0x8B5CF6, 0x64748B,
        0xF43F5E, 0x34D399
    };
    static const uint32_t light[] = {
        0x2563EB, 0x6846E8, 0x087F72, 0xD97706, 0xD6385C,
        0xC02678, 0x0891B2, 0x16803D, 0xA16207, 0x059669,
        0xD97706, 0xBE123C, 0x4F46E5, 0x7C3AED, 0x475569,
        0xE11D48, 0x10B981
    };
    return lv_color_hex(
        isLight() ? light[(int)activeAccent] : dark[(int)activeAccent]
    );
}

lv_color_t accentSoft() {
    static const uint32_t dark[] = {
        0x76A9FA, 0xA78BFA, 0x5EEAD4, 0xFBC45A, 0xFB87A1,
        0xF38BBB, 0x67E8F9, 0x86EFAC, 0xFDE047, 0x6EE7B7,
        0xFCD34D, 0xFDA4AF, 0xA5B4FC, 0xC4B5FD, 0x94A3B8,
        0xFDA4AF, 0x6EE7B7
    };
    static const uint32_t light[] = {
        0x5F82E8, 0x826BE8, 0x31998E, 0xB96A0B, 0xC95B75,
        0xBE4F89, 0x2892A8, 0x3A8D54, 0x9A7215, 0x34D399,
        0xFBBF24, 0xFB7185, 0x818CF8, 0xA78BFA, 0x64748B,
        0xFB7185, 0x34D399
    };
    return lv_color_hex(
        isLight() ? light[(int)activeAccent] : dark[(int)activeAccent]
    );
}

lv_color_t border()          { return lv_color_hex(isLight() ? 0xD6DCE7 : 0x343538); }
lv_color_t track()           { return lv_color_hex(isLight() ? 0xE8ECF2 : 0x3A3B3E); }
lv_color_t success()         { return lv_color_hex(isLight() ? 0x16875D : 0x8DE3B0); }
lv_color_t warning()         { return lv_color_hex(isLight() ? 0xC98200 : 0xF7C95C); }
lv_color_t danger()          { return lv_color_hex(isLight() ? 0xD93648 : 0xFF6673); }
lv_color_t coral()           { return lv_color_hex(isLight() ? 0xC84C5A : 0xF29CA3); }
lv_color_t muted()           { return lv_color_hex(isLight() ? 0x667085 : 0xA0A2A6); }
lv_color_t text()            { return lv_color_hex(isLight() ? 0x101828 : 0xF2F3F4); }

const lv_font_t *bodyFont() {
    return DISPLAY_CLASS_SMALL
        ? &lv_font_montserrat_10
        : &lv_font_montserrat_14;
}

const lv_font_t *titleFont() {
    return DISPLAY_CLASS_SMALL
        ? &lv_font_montserrat_10
        : &lv_font_montserrat_14;
}

const lv_font_t *heroFont() {
    return &lv_font_montserrat_20;
}

void styleScreen(lv_obj_t *obj) {
    if (obj == nullptr) return;
    lv_obj_set_style_bg_color(obj, background(), 0);
    lv_obj_set_style_bg_grad_color(obj, backgroundBottom(), 0);
    lv_obj_set_style_bg_grad_dir(obj, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
}

void styleCard(lv_obj_t *obj, bool selected) {
    if (obj == nullptr) return;
    lv_obj_set_style_bg_color(
        obj,
        selected ? surfaceSelected() : surface(),
        0
    );
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, selected ? 2 : 1, 0);
    lv_obj_set_style_border_color(
        obj,
        selected ? accent() : border(),
        0
    );
    lv_obj_set_style_radius(obj, cardRadius(), 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
}

void styleButton(lv_obj_t *obj, bool selected, bool primary) {
    if (obj == nullptr) return;
    lv_obj_set_style_bg_color(
        obj,
        primary ? accent() : (selected ? surfaceSelected() : button()),
        0
    );
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, selected ? 2 : 0, 0);
    lv_obj_set_style_border_color(obj, accent(), 0);
    lv_obj_set_style_radius(obj, innerRadius(), 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
}

void styleScreenTitle(lv_obj_t *label) {
    if (label == nullptr) return;
    lv_obj_set_style_text_font(label, titleFont(), 0);
    lv_obj_set_style_text_color(label, text(), 0);
}

void styleScreenSubtitle(lv_obj_t *label) {
    if (label == nullptr) return;
    lv_obj_set_style_text_font(label, bodyFont(), 0);
    lv_obj_set_style_text_color(label, muted(), 0);
}

void formatRecolorText(const char *input, char *output, size_t outputSize) {
    if (output == nullptr || outputSize == 0) return;
    output[0] = '\0';
    if (input == nullptr) return;
    if (!isLight()) {
        snprintf(output, outputSize, "%s", input);
        return;
    }

    struct ColorTag {
        const char *dark;
        const char *light;
    };
    static const ColorTag tags[] = {
        {"#F4F7FB", "#101828"},
        {"#718099", "#667085"},
        {"#F7C95C", "#A86400"},
        {"#F29CA3", "#A93345"},
        {"#FF6673", "#C6283D"},
        {"#8DE3B0", "#16875D"}
    };

    size_t written = 0;
    while (*input != '\0' && written + 1 < outputSize) {
        const char *replacement = nullptr;
        size_t tokenLength = 0;
        for (const ColorTag &tag : tags) {
            const size_t length = strlen(tag.dark);
            if (strncmp(input, tag.dark, length) == 0) {
                replacement = tag.light;
                tokenLength = length;
                break;
            }
        }
        if (replacement != nullptr) {
            while (*replacement != '\0' && written + 1 < outputSize) {
                output[written++] = *replacement++;
            }
            input += tokenLength;
        } else {
            output[written++] = *input++;
        }
    }
    output[written] = '\0';
}

}  // namespace UiTheme
