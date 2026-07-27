#include "UiDashboardTheme.h"

namespace {

UiThemeMode activeMode = UI_THEME_DARK;
UiAccentColor activeAccent = UI_ACCENT_BLUE;

uint32_t accentHex(UiThemeMode mode, UiAccentColor accent) {
    static const uint32_t DARK[] = {
        0x3B82F6, 0x7C5CFC, 0x14B8A6, 0xF59E0B, 0xEF476F,
        0xEC4899, 0x06B6D4, 0x22C55E, 0xEAB308, 0x10B981,
        0xF59E0B, 0xE11D48, 0x6366F1, 0x8B5CF6, 0x64748B,
        0xF43F5E, 0x34D399
    };
    static const uint32_t LIGHT[] = {
        0x2563EB, 0x6846E8, 0x087F72, 0xD97706, 0xD6385C,
        0xC02678, 0x0891B2, 0x16803D, 0xA16207, 0x059669,
        0xD97706, 0xBE123C, 0x4F46E5, 0x7C3AED, 0x475569,
        0xE11D48, 0x10B981
    };
    const uint8_t index = accent < UI_ACCENT_COUNT ? accent : UI_ACCENT_BLUE;
    return mode == UI_THEME_LIGHT ? LIGHT[index] : DARK[index];
}

uint32_t mappedHex(uint32_t darkHex, UiThemeMode mode, UiAccentColor accent) {
    if (darkHex == 0x4A92F7) return accentHex(mode, accent);
    if (mode != UI_THEME_LIGHT) return darkHex;
    switch (darkHex) {
        case 0x000000: return 0xF8FAFC;
        case 0x131416: return 0xF4F6F8;
        case 0x101113: return 0xE9EDF2;
        case 0x1C1D1F: return 0xFFFFFF;
        case 0x343538: return 0xD1D7E0;
        case 0x363739: return 0xE5E9EF;
        case 0x3A3B3E: return 0xD7DCE4;
        case 0xF2F3F4: return 0x15171A;
        case 0xA0A2A6: return 0x667085;
        case 0x83B94B: return 0x16875D;
        case 0x111214: return 0xF1F3F5;
        case 0x7A7D82: return 0x9CA3AF;
        case 0x263952: return 0xE8EEF9;
        default: return darkHex;
    }
}

void remapProperty(
    lv_obj_t *object,
    lv_style_prop_t property,
    lv_style_selector_t selector,
    UiThemeMode fromMode,
    UiAccentColor fromAccent,
    UiThemeMode toMode,
    UiAccentColor toAccent
) {
    lv_style_value_t value;
    if (
        lv_obj_get_local_style_prop(object, property, &value, selector) !=
        LV_STYLE_RES_FOUND
    ) return;
    static const uint32_t TOKENS[] = {
        0x000000, 0x131416, 0x101113, 0x1C1D1F, 0x343538,
        0x363739, 0x3A3B3E, 0xF2F3F4, 0xA0A2A6, 0x4A92F7,
        0x83B94B, 0x111214, 0x7A7D82, 0x263952
    };
    for (uint32_t token : TOKENS) {
        const lv_color_t from = lv_color_hex(
            mappedHex(token, fromMode, fromAccent)
        );
        if (!lv_color_eq(value.color, from)) continue;
        value.color = lv_color_hex(mappedHex(token, toMode, toAccent));
        lv_obj_set_local_style_prop(object, property, value, selector);
        return;
    }
}

void remapTree(
    lv_obj_t *object,
    UiThemeMode fromMode,
    UiAccentColor fromAccent,
    UiThemeMode toMode,
    UiAccentColor toAccent
) {
    if (object == nullptr) return;
    static const lv_style_prop_t PROPERTIES[] = {
        LV_STYLE_BG_COLOR,
        LV_STYLE_BG_GRAD_COLOR,
        LV_STYLE_BORDER_COLOR,
        LV_STYLE_TEXT_COLOR,
        LV_STYLE_IMAGE_RECOLOR,
        LV_STYLE_SHADOW_COLOR,
        LV_STYLE_OUTLINE_COLOR
    };
    static const lv_style_selector_t SELECTORS[] = {
        0,
        LV_STATE_PRESSED,
        LV_STATE_FOCUSED,
        LV_PART_MAIN,
        LV_PART_INDICATOR,
        LV_PART_ITEMS,
        (lv_style_selector_t)(
            (uint32_t)LV_PART_ITEMS | (uint32_t)LV_STATE_PRESSED
        )
    };
    for (lv_style_selector_t selector : SELECTORS) {
        for (lv_style_prop_t property : PROPERTIES) {
            remapProperty(
                object,
                property,
                selector,
                fromMode,
                fromAccent,
                toMode,
                toAccent
            );
        }
    }
    const uint32_t count = lv_obj_get_child_count(object);
    for (uint32_t index = 0; index < count; index++) {
        remapTree(
            lv_obj_get_child(object, index),
            fromMode,
            fromAccent,
            toMode,
            toAccent
        );
    }
}

}  // namespace

void UiDashboardTheme_configure(UiThemeMode mode, UiAccentColor accent) {
    activeMode = mode == UI_THEME_LIGHT ? UI_THEME_LIGHT : UI_THEME_DARK;
    activeAccent = accent < UI_ACCENT_COUNT ? accent : UI_ACCENT_BLUE;
}

lv_color_t UiDashboardTheme_color(uint32_t darkHex) {
    return lv_color_hex(mappedHex(darkHex, activeMode, activeAccent));
}

void UiDashboardTheme_apply(
    lv_obj_t *root,
    UiThemeMode mode,
    UiAccentColor accent
) {
    const UiThemeMode targetMode =
        mode == UI_THEME_LIGHT ? UI_THEME_LIGHT : UI_THEME_DARK;
    const UiAccentColor targetAccent =
        accent < UI_ACCENT_COUNT ? accent : UI_ACCENT_BLUE;
    remapTree(
        root,
        activeMode,
        activeAccent,
        targetMode,
        targetAccent
    );
    activeMode = targetMode;
    activeAccent = targetAccent;
}
