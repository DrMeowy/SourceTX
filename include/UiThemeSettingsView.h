#ifndef UI_THEME_SETTINGS_VIEW_H
#define UI_THEME_SETTINGS_VIEW_H

#include <lvgl.h>

#include "Types.h"

typedef void (*UiThemeSettingsView_ActivateFn)(int action);
typedef void (*UiThemeSettingsView_FocusFn)(int row);

static constexpr int UI_THEME_ACTION_MODE_BASE = 700;
static constexpr int UI_THEME_ACTION_ACCENT_BASE = 710;

void UiThemeSettingsView_begin(lv_obj_t *parent);
void UiThemeSettingsView_setActivateCallback(
    UiThemeSettingsView_ActivateFn callback
);
void UiThemeSettingsView_setFocusCallback(UiThemeSettingsView_FocusFn callback);
void UiThemeSettingsView_show(
    UiThemeMode mode,
    UiAccentColor accent,
    int selectedRow
);
void UiThemeSettingsView_hide();

#endif
