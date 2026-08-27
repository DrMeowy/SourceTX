#ifndef UI_TABBED_MENU_VIEW_H
#define UI_TABBED_MENU_VIEW_H

#include <lvgl.h>
#include "UiInlineDropdown.h"
#include "UiInlineSlider.h"

static constexpr int UI_TABBED_MENU_ACTION_TAB_BASE = 1600;

typedef void (*UiTabbedMenuView_ActivateFn)(int actionOrItem);
typedef void (*UiTabbedMenuView_FocusFn)(int actionOrItem);

void UiTabbedMenuView_begin(lv_obj_t *parent);
void UiTabbedMenuView_setActivateCallback(
    UiTabbedMenuView_ActivateFn callback
);
void UiTabbedMenuView_setFocusCallback(UiTabbedMenuView_FocusFn callback);
void UiTabbedMenuView_setNextLandscapeTabGap(int gap);
void UiTabbedMenuView_show(
    const char *const tabs[],
    int tabCount,
    int selectedTab,
    int activeTab,
    const char *const items[],
    int itemCount,
    int selectedItem,
    const char *footer
);
void UiTabbedMenuView_showWithDropdowns(
    const char *const tabs[],
    int tabCount,
    int selectedTab,
    int activeTab,
    const char *const items[],
    int itemCount,
    int selectedItem,
    const char *footer,
    const UiInlineDropdownSpec dropdowns[],
    int dropdownCount
);
void UiTabbedMenuView_showWithControls(
    const char *const tabs[],
    int tabCount,
    int selectedTab,
    int activeTab,
    const char *const items[],
    int itemCount,
    int selectedItem,
    const char *footer,
    const UiInlineDropdownSpec dropdowns[],
    int dropdownCount,
    const UiInlineSliderSpec sliders[],
    int sliderCount
);
bool UiTabbedMenuView_openDropdownForItem(int itemIndex);
void UiTabbedMenuView_setItemEnabled(int itemIndex, bool enabled);
void UiTabbedMenuView_updateItemText(int itemIndex, const char *text);
void UiTabbedMenuView_hide();
void UiTabbedMenuView_release();

#endif
