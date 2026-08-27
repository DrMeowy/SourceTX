#include "UiDashboardTheme.h"

#include "UiStylePaletteRemap.h"

namespace {

UiThemeMode activeMode = UI_THEME_DARK;
UiAccentColor activeAccent = UI_ACCENT_BLUE;

uint32_t blendHex(uint32_t foreground, uint32_t background, uint8_t amount) {
    const uint32_t inverse = 255U - amount;
    const uint32_t red =
        (((foreground >> 16) & 0xFFU) * amount +
         ((background >> 16) & 0xFFU) * inverse + 127U) / 255U;
    const uint32_t green =
        (((foreground >> 8) & 0xFFU) * amount +
         ((background >> 8) & 0xFFU) * inverse + 127U) / 255U;
    const uint32_t blue =
        ((foreground & 0xFFU) * amount +
         (background & 0xFFU) * inverse + 127U) / 255U;
    return (red << 16) | (green << 8) | blue;
}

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

uint32_t selectedSurfaceHex(UiThemeMode mode, UiAccentColor accent) {
    const bool light = mode == UI_THEME_LIGHT;
    return blendHex(
        accentHex(mode, accent),
        light ? 0xFFFFFF : 0x1C1D1F,
        light ? 51 : 76
    );
}

uint32_t mappedHex(uint32_t darkHex, UiThemeMode mode, UiAccentColor accent) {
    if (darkHex == 0x4A92F7) return accentHex(mode, accent);
    if (darkHex == 0x263952) return selectedSurfaceHex(mode, accent);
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
        default: return darkHex;
    }
}

struct DashboardTransition {
    UiThemeMode fromMode;
    UiAccentColor fromAccent;
    UiThemeMode toMode;
    UiAccentColor toAccent;
};

bool mapDashboardColor(
    lv_color_t source,
    lv_color_t &mapped,
    void *context
) {
    const auto *transition = static_cast<const DashboardTransition *>(context);
    if (transition == nullptr) return false;
    static const uint32_t TOKENS[] = {
        0x000000, 0x131416, 0x101113, 0x1C1D1F, 0x343538,
        0x363739, 0x3A3B3E, 0xF2F3F4, 0xA0A2A6, 0x4A92F7,
        0x83B94B, 0x111214, 0x7A7D82, 0x263952
    };
    for (uint32_t token : TOKENS) {
        const lv_color_t from = lv_color_hex(
            mappedHex(token, transition->fromMode, transition->fromAccent)
        );
        if (!lv_color_eq(source, from)) continue;
        mapped = lv_color_hex(mappedHex(
            token, transition->toMode, transition->toAccent));
        return true;
    }
    return false;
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
    DashboardTransition transition = {
        activeMode,
        activeAccent,
        targetMode,
        targetAccent
    };
    UiStylePaletteRemap_tree(root, mapDashboardColor, &transition);
    activeMode = targetMode;
    activeAccent = targetAccent;
}
