#ifndef UI_DASHBOARD_THEME_H
#define UI_DASHBOARD_THEME_H

#include <lvgl.h>

#include "Types.h"

void UiDashboardTheme_configure(UiThemeMode mode, UiAccentColor accent);
lv_color_t UiDashboardTheme_color(uint32_t darkHex);
void UiDashboardTheme_apply(
    lv_obj_t *root,
    UiThemeMode mode,
    UiAccentColor accent
);

#endif
