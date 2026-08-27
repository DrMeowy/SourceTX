#ifndef UI_THEME_SETTINGS_VIEW_H
#define UI_THEME_SETTINGS_VIEW_H

#include <lvgl.h>

#include "Types.h"

typedef void (*UiThemeSettingsView_ActivateFn)(int action);
typedef void (*UiThemeSettingsView_FocusFn)(int row);

// Keep theme actions outside the 700-705 range reserved by the settings category rail. A collision here
// previously made the Light option (701) navigate to Advanced Settings instead of applying the theme.
static constexpr int UI_THEME_ACTION_MODE_BASE = 800;
static constexpr int UI_THEME_ACTION_ACCENT_BASE = 810;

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
void UiThemeSettingsView_release();

#endif
