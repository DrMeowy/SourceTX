#include "UiStylePaletteRemap.h"

// Direct style access avoids per-property selector scans in LVGL 9.5.
#include <src/core/lv_obj_private.h>
#include <src/core/lv_obj_style_private.h>

namespace {

bool isColorProperty(lv_style_prop_t property) {
    switch (property) {
        case LV_STYLE_BG_COLOR:
        case LV_STYLE_BG_GRAD_COLOR:
        case LV_STYLE_BORDER_COLOR:
        case LV_STYLE_OUTLINE_COLOR:
        case LV_STYLE_SHADOW_COLOR:
        case LV_STYLE_IMAGE_RECOLOR:
        case LV_STYLE_LINE_COLOR:
        case LV_STYLE_ARC_COLOR:
        case LV_STYLE_TEXT_COLOR:
        case LV_STYLE_DROP_SHADOW_COLOR:
            return true;
        default:
            return false;
    }
}

uint32_t remapObject(
    lv_obj_t *object,
    UiStylePaletteMapFn mapColor,
    void *context
) {
    if (object == nullptr || mapColor == nullptr) return 0;
    uint32_t changed = 0;

    for (uint16_t styleIndex = 0;
         styleIndex < object->style_cnt;
         styleIndex++) {
        lv_obj_style_t &entry = object->styles[styleIndex];
        if (!entry.is_local || entry.is_trans || entry.style == nullptr) {
            continue;
        }

        lv_style_t *style = const_cast<lv_style_t *>(entry.style);
        if (lv_style_is_const(style) || style->values_and_props == nullptr ||
            style->prop_cnt == 0) {
            continue;
        }

        auto *values = static_cast<lv_style_value_t *>(
            style->values_and_props);
        auto *propertyBytes = static_cast<uint8_t *>(
            style->values_and_props) +
            style->prop_cnt * sizeof(lv_style_value_t);
        auto *properties = reinterpret_cast<lv_style_prop_t *>(propertyBytes);

        for (uint8_t propertyIndex = 0;
             propertyIndex < style->prop_cnt;
             propertyIndex++) {
            if (!isColorProperty(properties[propertyIndex])) continue;
            lv_color_t mapped;
            if (!mapColor(values[propertyIndex].color, mapped, context)) {
                continue;
            }
            values[propertyIndex].color = mapped;
            changed++;
        }
    }

    const uint32_t childCount = lv_obj_get_child_count(object);
    for (uint32_t index = 0; index < childCount; index++) {
        changed += remapObject(
            lv_obj_get_child(object, index), mapColor, context);
    }
    return changed;
}

}  // namespace

uint32_t UiStylePaletteRemap_tree(
    lv_obj_t *root,
    UiStylePaletteMapFn mapColor,
    void *context
) {
    return remapObject(root, mapColor, context);
}
