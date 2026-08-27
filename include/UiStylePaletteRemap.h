#pragma once

#include <lvgl.h>
#include <stdint.h>

typedef bool (*UiStylePaletteMapFn)(
    lv_color_t source,
    lv_color_t &mapped,
    void *context
);

// Remap color-valued local style properties in an LVGL object tree. The
// caller performs the final style refresh after all related trees are done.
uint32_t UiStylePaletteRemap_tree(
    lv_obj_t *root,
    UiStylePaletteMapFn mapColor,
    void *context
);
