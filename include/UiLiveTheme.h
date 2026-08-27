#ifndef UI_LIVE_THEME_H
#define UI_LIVE_THEME_H

#include <lvgl.h>

#include "Types.h"

// Applies a new SourceTX palette to the existing LVGL object tree. The update
// is deferred briefly so the loading overlay can render before recoloring.
void UiLiveTheme_apply(
    lv_obj_t *screen,
    UiThemeMode mode,
    UiAccentColor accent
);
void UiLiveTheme_cancel();

#endif
