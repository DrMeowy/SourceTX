#ifndef UI_SETTINGS_SPLIT_VIEW_H
#define UI_SETTINGS_SPLIT_VIEW_H

#include <lvgl.h>

// Settings-specific actions live outside the ordinary list-index range.
static constexpr int UI_SETTINGS_ACTION_CATEGORY_BASE = 700;
static constexpr int UI_SETTINGS_ACTION_CLOSE = 704;

typedef void (*UiSettingsSplitView_ActivateFn)(int itemIndex);
typedef void (*UiSettingsSplitView_FocusFn)(int itemIndex);

void UiSettingsSplitView_begin(lv_obj_t *parent);
void UiSettingsSplitView_setActivateCallback(
    UiSettingsSplitView_ActivateFn callback
);
void UiSettingsSplitView_setFocusCallback(
    UiSettingsSplitView_FocusFn callback
);

void UiSettingsSplitView_showDrawer(
    const char *const categories[],
    int categoryCount,
    int selectedCategory,
    bool animate
);

void UiSettingsSplitView_showWorkspace(
    const char *categoryTitle,
    const char *const categories[],
    int categoryCount,
    int selectedCategory,
    const char *const items[],
    int itemCount,
    int selectedItem,
    bool categoryFocused
);

bool UiSettingsSplitView_isDrawerVisible();
void UiSettingsSplitView_hide();

#endif
