#ifndef UI_MENU_VIEW_H
#define UI_MENU_VIEW_H

#include <lvgl.h>
#include "UiInlineDropdown.h"
#include "UiInlineSlider.h"

typedef void (*UiMenuView_ActivateFn)(int itemIndex);
typedef void (*UiMenuView_FocusFn)(int itemIndex);

void UiMenuView_begin(lv_obj_t *parent);
void UiMenuView_setActivateCallback(UiMenuView_ActivateFn callback);
void UiMenuView_setFocusCallback(UiMenuView_FocusFn callback);
void UiMenuView_show(
    const char *title,
    const char *subtitle,
    const char *const items[],
    int itemCount,
    int selectedIndex,
    const char *footer
);
void UiMenuView_showWithDropdowns(
    const char *title,
    const char *subtitle,
    const char *const items[],
    int itemCount,
    int selectedIndex,
    const char *footer,
    const UiInlineDropdownSpec dropdowns[],
    int dropdownCount
);
void UiMenuView_showWithControls(
    const char *title,
    const char *subtitle,
    const char *const items[],
    int itemCount,
    int selectedIndex,
    const char *footer,
    const UiInlineDropdownSpec dropdowns[],
    int dropdownCount,
    const UiInlineSliderSpec sliders[],
    int sliderCount
);
// Updates one row in place without rebuilding the list, changing scroll
// position, or disturbing an active touch gesture.
void UiMenuView_updateItemText(int itemIndex, const char *text);
// Opens an inline selector from the full row hit target.
bool UiMenuView_openDropdownForItem(int itemIndex);
void UiMenuView_hide();
void UiMenuView_release();

#endif
