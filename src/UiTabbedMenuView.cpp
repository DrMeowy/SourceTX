#include "UiTabbedMenuView.h"

#include <Arduino.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "DisplayConfig.h"
#include "UiTheme.h"

namespace {

constexpr int MAX_TABS = 5;
constexpr int MAX_ITEMS = 13;
// Five clock fields and the multi-pin LED editor both fit on one tab without
// navigating into legacy value screens.
constexpr int INLINE_DROPDOWN_MAX = 11;
constexpr int INLINE_SLIDER_MAX = 2;
#if DISPLAY_CLASS_SMALL
constexpr int MARGIN = 4;
constexpr int TAB_Y = 2;
constexpr int TAB_HEIGHT = 25;
constexpr int LIST_Y = 31;
constexpr int TAB_WIDTH = 32;
constexpr int TAB_GAP = 4;
constexpr int FOOTER_HEIGHT = 11;
constexpr int ROW_HEIGHT = 27;
#else
constexpr int MARGIN = 8;
constexpr int TAB_Y = 4;
constexpr int TAB_HEIGHT = 29;
constexpr int LIST_Y = 39;
constexpr int TAB_WIDTH = 92;
constexpr int TAB_GAP = 10;
constexpr int FOOTER_HEIGHT = 20;
constexpr int ROW_HEIGHT = 35;
#endif
int viewHeight() { return DisplayConfig_height() - UI_CONTENT_Y; }
int listHeight() {
    return viewHeight() - LIST_Y - FOOTER_HEIGHT - 2;
}
constexpr int INLINE_DROPDOWN_HEIGHT = DISPLAY_CLASS_SMALL ? 24 : 29;
constexpr int INLINE_SLIDER_HEIGHT = DISPLAY_CLASS_SMALL ? 12 : 16;

lv_obj_t *container = nullptr;
lv_obj_t *tabButtons[MAX_TABS] = {nullptr};
lv_obj_t *tabLabels[MAX_TABS] = {nullptr};
lv_obj_t *tabActiveBars[MAX_TABS] = {nullptr};
lv_obj_t *viewport = nullptr;
lv_obj_t *rows[MAX_ITEMS] = {nullptr};
lv_obj_t *rowLabels[MAX_ITEMS] = {nullptr};
lv_obj_t *inlineDropdowns[INLINE_DROPDOWN_MAX] = {nullptr};
int inlineDropdownItems[INLINE_DROPDOWN_MAX] = {};
int inlineDropdownActions[INLINE_DROPDOWN_MAX] = {};
int activeInlineDropdownCount = 0;
bool updatingInlineDropdowns = false;
lv_obj_t *inlineSliders[INLINE_SLIDER_MAX] = {nullptr};
int inlineSliderItems[INLINE_SLIDER_MAX] = {-1, -1};
int inlineSliderActions[INLINE_SLIDER_MAX] = {0, 0};
int inlineSliderSteps[INLINE_SLIDER_MAX] = {1, 1};
int activeInlineSliderCount = 0;
bool updatingInlineSliders = false;
lv_obj_t *footerLabel = nullptr;
int visibleTabCount = 0;
int visibleItemCount = 0;
int selectedTabIndex = 0;
int selectedItemIndex = 0;
int activeTabIndex = -1;
int nextLandscapeTabGap = -1;
int pressedAction = -1;
bool touchMoved = false;
lv_point_t touchStart = {0, 0};
bool itemEnabled[MAX_ITEMS] = {true, true, true, true, true, true, true, true};
UiTabbedMenuView_ActivateFn activateCallback = nullptr;
UiTabbedMenuView_FocusFn focusCallback = nullptr;

void refreshVisuals();

void closeInlineDropdowns() {
    for (int index = 0; index < activeInlineDropdownCount; index++) {
        if (inlineDropdowns[index] != nullptr) {
            lv_dropdown_close(inlineDropdowns[index]);
        }
    }
}

void handleViewportScroll(lv_event_t *) {
    closeInlineDropdowns();
}

void handleContainerPress(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_PRESSED) {
        closeInlineDropdowns();
    }
}

void styleInlineDropdown(lv_obj_t *dropdown) {
    lv_dropdown_set_symbol(dropdown, LV_SYMBOL_DOWN);
    lv_obj_set_style_bg_color(dropdown, UiTheme::button(), 0);
    lv_obj_set_style_text_color(dropdown, UiTheme::text(), 0);
    lv_obj_set_style_text_font(dropdown, UiTheme::bodyFont(), 0);
    lv_obj_set_style_border_width(dropdown, 1, 0);
    lv_obj_set_style_border_color(dropdown, UiTheme::border(), 0);
    lv_obj_set_style_radius(dropdown, UiTheme::innerRadius(), 0);
    lv_obj_t *list = lv_dropdown_get_list(dropdown);
    lv_obj_clear_flag(list, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_style_bg_color(list, UiTheme::surface(), 0);
    lv_obj_set_style_text_color(list, UiTheme::text(), 0);
    lv_obj_set_style_text_font(list, UiTheme::bodyFont(), 0);
    lv_obj_set_style_border_width(list, 1, 0);
    lv_obj_set_style_border_color(list, UiTheme::border(), 0);
    lv_obj_set_style_radius(list, UiTheme::cardRadius(), 0);
    lv_obj_set_style_bg_color(
        list, UiTheme::accent(),
        (lv_style_selector_t)(
            (uint32_t)LV_PART_SELECTED | (uint32_t)LV_STATE_CHECKED));
    lv_obj_set_style_text_color(
        list, lv_color_white(),
        (lv_style_selector_t)(
            (uint32_t)LV_PART_SELECTED | (uint32_t)LV_STATE_CHECKED));
}

void handleInlineDropdown(lv_event_t *event) {
    const int index = (int)(intptr_t)lv_event_get_user_data(event);
    if (index < 0 || index >= activeInlineDropdownCount) return;
    const int item = inlineDropdownItems[index];
    if (item < 0 || item >= visibleItemCount || !itemEnabled[item]) return;
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        selectedItemIndex = inlineDropdownItems[index];
        refreshVisuals();
        if (focusCallback != nullptr) focusCallback(selectedItemIndex);
    } else if (code == LV_EVENT_VALUE_CHANGED &&
        !updatingInlineDropdowns && activateCallback != nullptr) {
        activateCallback(
            inlineDropdownActions[index] +
            (int)lv_dropdown_get_selected(inlineDropdowns[index]));
    }
}

void styleInlineSlider(lv_obj_t *slider) {
    lv_obj_set_height(slider, INLINE_SLIDER_HEIGHT);
    lv_obj_set_style_bg_color(slider, UiTheme::track(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, UiTheme::accent(), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, UiTheme::accentSoft(), LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, DISPLAY_CLASS_SMALL ? 3 : 5, LV_PART_KNOB);
}

void handleInlineSlider(lv_event_t *event) {
    const int index = (int)(intptr_t)lv_event_get_user_data(event);
    if (index < 0 || index >= activeInlineSliderCount) return;
    const int item = inlineSliderItems[index];
    if (item < 0 || item >= visibleItemCount || !itemEnabled[item]) return;
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        selectedItemIndex = item;
        refreshVisuals();
        if (focusCallback != nullptr) focusCallback(item);
        return;
    }
    // Keep the drag path local to LVGL. Dispatching VALUE_CHANGED into an editor redraw recreated/reformatted
    // the full tabbed page many times per gesture, which was the source of the visibly sticky sliders.
    if ((code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST) ||
        updatingInlineSliders || activateCallback == nullptr) return;
    int value = (int)lv_slider_get_value(inlineSliders[index]);
    const int minimum = (int)lv_slider_get_min_value(inlineSliders[index]);
    const int step = inlineSliderSteps[index] > 0
        ? inlineSliderSteps[index]
        : 1;
    value = minimum + ((value - minimum + step / 2) / step) * step;
    value = constrain(
        value,
        minimum,
        (int)lv_slider_get_max_value(inlineSliders[index])
    );
    if (value != (int)lv_slider_get_value(inlineSliders[index])) {
        updatingInlineSliders = true;
        lv_slider_set_value(inlineSliders[index], value, LV_ANIM_OFF);
        updatingInlineSliders = false;
    }
    activateCallback(inlineSliderActions[index] + value);
}

bool releaseInside(lv_event_t *event, lv_obj_t *object) {
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr || object == nullptr) return false;
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(object, &area);
    return point.x >= area.x1 && point.x <= area.x2 &&
        point.y >= area.y1 && point.y <= area.y2;
}

void refreshVisuals() {
    for (int tab = 0; tab < visibleTabCount; tab++) {
        UiTheme::styleButton(tabButtons[tab], tab == selectedTabIndex, false);
        lv_obj_set_style_text_color(
            tabLabels[tab],
            tab == selectedTabIndex ? UiTheme::text() : UiTheme::muted(),
            0
        );
        UiTheme::setVisible(tabActiveBars[tab], tab == activeTabIndex);
    }
    for (int item = 0; item < visibleItemCount; item++) {
        const bool selected = item == selectedItemIndex;
        lv_obj_set_style_bg_color(
            rows[item],
            selected && itemEnabled[item]
                ? UiTheme::surfaceSelected()
                : UiTheme::surface(),
            0
        );
        lv_obj_set_style_text_color(
            rowLabels[item],
            !itemEnabled[item]
                ? UiTheme::border()
                : (selected ? UiTheme::text() : UiTheme::muted()),
            0
        );
    }
}

void ensureSelectedVisible() {
    if (viewport == nullptr || selectedItemIndex < 0) return;
    const int top = selectedItemIndex * ROW_HEIGHT;
    const int bottom = top + ROW_HEIGHT;
    int scrollY = lv_obj_get_scroll_y(viewport);
    if (scrollY < 0) scrollY = 0;
    if (top < scrollY) {
        lv_obj_scroll_to_y(viewport, top, LV_ANIM_OFF);
    } else if (bottom > scrollY + listHeight()) {
        lv_obj_scroll_to_y(viewport, bottom - listHeight(), LV_ANIM_OFF);
    }
}

void handleInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING &&
        code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST) return;
    const int action = (int)(intptr_t)lv_event_get_user_data(event);
    if (action >= 0 && action < MAX_ITEMS && !itemEnabled[action]) return;
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr) return;
    lv_point_t point;
    lv_indev_get_point(indev, &point);

    if (code == LV_EVENT_PRESSED) {
        closeInlineDropdowns();
        pressedAction = action;
        touchMoved = false;
        touchStart = point;
        if (action >= UI_TABBED_MENU_ACTION_TAB_BASE) {
            selectedTabIndex = action - UI_TABBED_MENU_ACTION_TAB_BASE;
        } else {
            selectedItemIndex = action;
        }
        refreshVisuals();
        if (focusCallback != nullptr) focusCallback(action);
        return;
    }
    if (code == LV_EVENT_PRESSING) {
        if (abs((int)point.x - (int)touchStart.x) >= 7 ||
            abs((int)point.y - (int)touchStart.y) >= 7) {
            touchMoved = true;
        }
        return;
    }
    if (code == LV_EVENT_RELEASED && !touchMoved &&
        pressedAction == action &&
        releaseInside(event, lv_event_get_current_target_obj(event)) &&
        activateCallback != nullptr) {
        activateCallback(action);
    }
    pressedAction = -1;
    touchMoved = false;
}

}  // namespace

void UiTabbedMenuView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;
    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DisplayConfig_width(), viewHeight());
    lv_obj_add_flag(container, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        container, handleContainerPress, LV_EVENT_PRESSED, nullptr);

    for (int tab = 0; tab < MAX_TABS; tab++) {
        tabButtons[tab] = UiTheme::createPanel(container, UiTheme::button());
        lv_obj_add_flag(tabButtons[tab], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            tabButtons[tab], handleInput, LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)(
                UI_TABBED_MENU_ACTION_TAB_BASE + tab))
        );
        tabLabels[tab] = lv_label_create(tabButtons[tab]);
        lv_obj_set_style_text_font(tabLabels[tab], UiTheme::titleFont(), 0);
        lv_label_set_long_mode(tabLabels[tab], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(tabLabels[tab], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_width(tabLabels[tab], 80);
        lv_obj_center(tabLabels[tab]);
        tabActiveBars[tab] = UiTheme::createPanel(
            tabButtons[tab], UiTheme::success());
        lv_obj_set_size(tabActiveBars[tab], 24, 3);
        lv_obj_align(tabActiveBars[tab], LV_ALIGN_BOTTOM_MID, 0, -2);
    }

    viewport = UiTheme::createPanel(container, UiTheme::surface());
    lv_obj_set_pos(viewport, MARGIN, LIST_Y);
    lv_obj_set_size(viewport,
        DisplayConfig_width() - MARGIN * 2, listHeight());
    UiTheme::styleCard(viewport, false);
    lv_obj_set_style_clip_corner(viewport, true, 0);
    lv_obj_add_flag(viewport, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(viewport, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    lv_obj_clear_flag(viewport, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(viewport, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(viewport, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_event_cb(
        viewport, handleViewportScroll, LV_EVENT_SCROLL, nullptr);

    for (int item = 0; item < MAX_ITEMS; item++) {
        rows[item] = UiTheme::createPanel(viewport, UiTheme::surface());
        lv_obj_set_pos(rows[item], 0, item * ROW_HEIGHT);
        lv_obj_set_size(rows[item],
            DisplayConfig_width() - MARGIN * 2 - 2, ROW_HEIGHT);
        lv_obj_set_style_radius(rows[item], 0, 0);
        lv_obj_set_style_border_color(rows[item], UiTheme::border(), 0);
        lv_obj_set_style_border_side(rows[item], LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(rows[item], 1, 0);
        lv_obj_add_flag(rows[item], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            rows[item], handleInput, LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)item)
        );
        rowLabels[item] = lv_label_create(rows[item]);
        lv_obj_set_style_text_font(rowLabels[item], UiTheme::bodyFont(), 0);
        lv_obj_set_width(
            rowLabels[item], DisplayConfig_width() - MARGIN * 2 - 28);
        lv_label_set_long_mode(rowLabels[item], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_align(rowLabels[item], LV_ALIGN_LEFT_MID, 12, 0);
    }

    for (int index = 0; index < INLINE_DROPDOWN_MAX; index++) {
        inlineDropdowns[index] = lv_dropdown_create(viewport);
        lv_obj_set_height(inlineDropdowns[index], INLINE_DROPDOWN_HEIGHT);
        styleInlineDropdown(inlineDropdowns[index]);
        lv_obj_add_event_cb(
            inlineDropdowns[index], handleInlineDropdown, LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)index));
        UiTheme::setVisible(inlineDropdowns[index], false);
    }

    for (int index = 0; index < INLINE_SLIDER_MAX; index++) {
        inlineSliders[index] = lv_slider_create(viewport);
        styleInlineSlider(inlineSliders[index]);
        lv_obj_add_event_cb(
            inlineSliders[index], handleInlineSlider, LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)index));
        UiTheme::setVisible(inlineSliders[index], false);
    }

    footerLabel = lv_label_create(container);
    lv_obj_set_style_text_font(footerLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(footerLabel, UiTheme::muted(), 0);
    lv_obj_set_width(footerLabel, DisplayConfig_width() - MARGIN * 2);
    lv_obj_set_style_text_align(footerLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(footerLabel, LV_ALIGN_BOTTOM_MID, 0, -2);
    UiTabbedMenuView_hide();
}

void UiTabbedMenuView_setActivateCallback(
    UiTabbedMenuView_ActivateFn callback
) {
    activateCallback = callback;
}

void UiTabbedMenuView_setFocusCallback(UiTabbedMenuView_FocusFn callback) {
    focusCallback = callback;
}

void UiTabbedMenuView_setNextLandscapeTabGap(int gap) {
    nextLandscapeTabGap = constrain(gap, 0, 32);
}

void UiTabbedMenuView_showWithControls(
    const char *const tabs[],
    int tabCount,
    int selectedTab,
    int activeTab,
    const char *const items[],
    int itemCount,
    int selectedItem,
    const char *footer,
    const UiInlineDropdownSpec dropdownSpecs[],
    int dropdownCount,
    const UiInlineSliderSpec sliderSpecs[],
    int sliderCount
) {
    if (container == nullptr) return;
    visibleTabCount = constrain(tabCount, 0, MAX_TABS);
    visibleItemCount = constrain(itemCount, 0, MAX_ITEMS);
    selectedTabIndex = constrain(selectedTab, 0,
        visibleTabCount > 0 ? visibleTabCount - 1 : 0);
    activeTabIndex = activeTab;
    selectedItemIndex = constrain(selectedItem, 0,
        visibleItemCount > 0 ? visibleItemCount - 1 : 0);
    for (int item = 0; item < MAX_ITEMS; item++) itemEnabled[item] = true;

    const bool portrait = DisplayConfig_isPortrait();
    const int activeTabGap = portrait
        ? 4
        : (nextLandscapeTabGap >= 0 ? nextLandscapeTabGap : TAB_GAP);
    nextLandscapeTabGap = -1;
    const int activeTabWidth = visibleTabCount > 0 &&
        portrait
        ? (DisplayConfig_width() - MARGIN * 2 -
            (visibleTabCount - 1) * activeTabGap) / visibleTabCount
        : TAB_WIDTH;
    const int groupWidth = visibleTabCount > 0
        ? visibleTabCount * activeTabWidth +
            (visibleTabCount - 1) * activeTabGap
        : 0;
    const int groupX = (DisplayConfig_width() - groupWidth) / 2;
    const int rowWidth = DisplayConfig_width() - MARGIN * 2 - 2;
    for (int tab = 0; tab < MAX_TABS; tab++) {
        const bool visible = tab < visibleTabCount;
        UiTheme::setVisible(tabButtons[tab], visible);
        if (!visible) continue;
        lv_obj_set_pos(
            tabButtons[tab],
            groupX + tab * (activeTabWidth + activeTabGap), TAB_Y);
        lv_obj_set_size(tabButtons[tab], activeTabWidth, TAB_HEIGHT);
        lv_obj_set_width(tabLabels[tab], activeTabWidth - 8);
        lv_label_set_text(tabLabels[tab], tabs[tab]);
    }
    for (int item = 0; item < MAX_ITEMS; item++) {
        const bool visible = item < visibleItemCount;
        UiTheme::setVisible(rows[item], visible);
        if (visible) {
            lv_obj_add_flag(rows[item], LV_OBJ_FLAG_CLICKABLE);
            lv_label_set_text(rowLabels[item], items[item]);
            lv_obj_set_width(rowLabels[item], rowWidth - 26);
        }
    }

    if (dropdownCount < 0) dropdownCount = 0;
    if (dropdownCount > INLINE_DROPDOWN_MAX) {
        dropdownCount = INLINE_DROPDOWN_MAX;
    }
    activeInlineDropdownCount = dropdownCount;
    updatingInlineDropdowns = true;
    for (int index = 0; index < INLINE_DROPDOWN_MAX; index++) {
        const bool visible = index < activeInlineDropdownCount &&
            dropdownSpecs != nullptr &&
            dropdownSpecs[index].itemIndex >= 0 &&
            dropdownSpecs[index].itemIndex < visibleItemCount;
        UiTheme::setVisible(inlineDropdowns[index], visible);
        if (!visible) {
            inlineDropdownItems[index] = -1;
            lv_dropdown_close(inlineDropdowns[index]);
            continue;
        }
        const UiInlineDropdownSpec &spec = dropdownSpecs[index];
        lv_obj_clear_state(inlineDropdowns[index], LV_STATE_DISABLED);
        inlineDropdownItems[index] = spec.itemIndex;
        inlineDropdownActions[index] = spec.actionBase;
        const bool explicitlyPlaced = spec.x >= 0;
        const int width = constrain(
            spec.width,
            explicitlyPlaced ? 58 : (DISPLAY_CLASS_SMALL ? 68 : 110),
            explicitlyPlaced ? rowWidth - 8 :
                (DISPLAY_CLASS_SMALL ? rowWidth - 54 : rowWidth - 170));
        lv_obj_set_width(inlineDropdowns[index], width);
        lv_obj_set_width(rowLabels[spec.itemIndex], rowWidth - width - 22);
        lv_obj_set_height(inlineDropdowns[index], INLINE_DROPDOWN_HEIGHT);
        lv_obj_set_pos(
            inlineDropdowns[index],
            explicitlyPlaced
                ? constrain(spec.x, 0, rowWidth - width)
                : rowWidth - width - (DISPLAY_CLASS_SMALL ? 4 : 8),
            spec.itemIndex * ROW_HEIGHT +
                (ROW_HEIGHT - INLINE_DROPDOWN_HEIGHT) / 2);
        const char *options = spec.options != nullptr ? spec.options : "NONE";
        const char *oldOptions = lv_dropdown_get_options(inlineDropdowns[index]);
        if (oldOptions == nullptr || strcmp(oldOptions, options) != 0) {
            lv_dropdown_set_options(inlineDropdowns[index], options);
        }
        lv_dropdown_set_selected(
            inlineDropdowns[index],
            spec.selectedOption >= 0 ? spec.selectedOption : 0);
        styleInlineDropdown(inlineDropdowns[index]);
        lv_obj_move_foreground(inlineDropdowns[index]);
    }
    updatingInlineDropdowns = false;
    if (sliderCount < 0) sliderCount = 0;
    if (sliderCount > INLINE_SLIDER_MAX) sliderCount = INLINE_SLIDER_MAX;
    activeInlineSliderCount = sliderCount;
    updatingInlineSliders = true;
    for (int index = 0; index < INLINE_SLIDER_MAX; index++) {
        const bool visible = index < activeInlineSliderCount &&
            sliderSpecs != nullptr &&
            sliderSpecs[index].itemIndex >= 0 &&
            sliderSpecs[index].itemIndex < visibleItemCount;
        UiTheme::setVisible(inlineSliders[index], visible);
        if (!visible) {
            inlineSliderItems[index] = -1;
            continue;
        }
        const UiInlineSliderSpec &spec = sliderSpecs[index];
        lv_obj_clear_state(inlineSliders[index], LV_STATE_DISABLED);
        inlineSliderItems[index] = spec.itemIndex;
        inlineSliderActions[index] = spec.actionBase;
        inlineSliderSteps[index] = spec.step > 0 ? spec.step : 1;
        const int width = constrain(
            spec.width,
            DISPLAY_CLASS_SMALL ? 68 : 110,
            DISPLAY_CLASS_SMALL ? rowWidth - 54 : rowWidth - 170);
        lv_obj_set_width(inlineSliders[index], width);
        lv_obj_set_width(rowLabels[spec.itemIndex], rowWidth - width - 27);
        lv_obj_set_height(inlineSliders[index], INLINE_SLIDER_HEIGHT);
        lv_obj_set_pos(
            inlineSliders[index],
            rowWidth - width - (DISPLAY_CLASS_SMALL ? 7 : 13),
            spec.itemIndex * ROW_HEIGHT +
                (ROW_HEIGHT - INLINE_SLIDER_HEIGHT) / 2);
        lv_slider_set_range(
            inlineSliders[index], spec.minimum, spec.maximum);
        lv_slider_set_value(
            inlineSliders[index],
            constrain(spec.value, spec.minimum, spec.maximum),
            LV_ANIM_OFF);
        styleInlineSlider(inlineSliders[index]);
        lv_obj_move_foreground(inlineSliders[index]);
    }
    updatingInlineSliders = false;
    if (visibleItemCount > 0) {
        lv_obj_set_height(rows[visibleItemCount - 1], ROW_HEIGHT);
        lv_obj_set_style_border_width(rows[visibleItemCount - 1], 0, 0);
    }
    lv_label_set_text(footerLabel, footer != nullptr ? footer : "");
    refreshVisuals();
    ensureSelectedVisible();
    UiTheme::setVisible(container, true);
}

void UiTabbedMenuView_showWithDropdowns(
    const char *const tabs[],
    int tabCount,
    int selectedTab,
    int activeTab,
    const char *const items[],
    int itemCount,
    int selectedItem,
    const char *footer,
    const UiInlineDropdownSpec dropdownSpecs[],
    int dropdownCount
) {
    UiTabbedMenuView_showWithControls(
        tabs, tabCount, selectedTab, activeTab, items, itemCount,
        selectedItem, footer, dropdownSpecs, dropdownCount, nullptr, 0);
}

void UiTabbedMenuView_show(
    const char *const tabs[],
    int tabCount,
    int selectedTab,
    int activeTab,
    const char *const items[],
    int itemCount,
    int selectedItem,
    const char *footer
) {
    UiTabbedMenuView_showWithDropdowns(
        tabs, tabCount, selectedTab, activeTab,
        items, itemCount, selectedItem, footer, nullptr, 0);
}

bool UiTabbedMenuView_openDropdownForItem(int itemIndex) {
    if (itemIndex < 0 || itemIndex >= visibleItemCount ||
        !itemEnabled[itemIndex]) return false;
    for (int index = 0; index < activeInlineDropdownCount; index++) {
        if (inlineDropdownItems[index] != itemIndex ||
            inlineDropdowns[index] == nullptr) continue;
        selectedItemIndex = itemIndex;
        refreshVisuals();
        if (focusCallback != nullptr) focusCallback(itemIndex);
        lv_dropdown_open(inlineDropdowns[index]);
        return true;
    }
    return false;
}

void UiTabbedMenuView_setItemEnabled(int itemIndex, bool enabled) {
    if (itemIndex < 0 || itemIndex >= visibleItemCount) return;
    itemEnabled[itemIndex] = enabled;
    if (enabled) lv_obj_add_flag(rows[itemIndex], LV_OBJ_FLAG_CLICKABLE);
    else lv_obj_clear_flag(rows[itemIndex], LV_OBJ_FLAG_CLICKABLE);
    for (int index = 0; index < activeInlineDropdownCount; index++) {
        if (inlineDropdownItems[index] != itemIndex) continue;
        if (enabled) lv_obj_clear_state(inlineDropdowns[index], LV_STATE_DISABLED);
        else lv_obj_add_state(inlineDropdowns[index], LV_STATE_DISABLED);
    }
    for (int index = 0; index < activeInlineSliderCount; index++) {
        if (inlineSliderItems[index] != itemIndex) continue;
        if (enabled) lv_obj_clear_state(inlineSliders[index], LV_STATE_DISABLED);
        else lv_obj_add_state(inlineSliders[index], LV_STATE_DISABLED);
    }
    refreshVisuals();
}

void UiTabbedMenuView_updateItemText(int itemIndex, const char *text) {
    if (itemIndex < 0 || itemIndex >= visibleItemCount ||
        rowLabels[itemIndex] == nullptr) return;
    lv_label_set_text(rowLabels[itemIndex], text != nullptr ? text : "");
}

void UiTabbedMenuView_hide() {
    if (container == nullptr) return;
    for (int index = 0; index < INLINE_DROPDOWN_MAX; index++) {
        if (inlineDropdowns[index] != nullptr) {
            lv_dropdown_close(inlineDropdowns[index]);
        }
    }
    activeInlineSliderCount = 0;
    for (int index = 0; index < INLINE_SLIDER_MAX; index++) {
        UiTheme::setVisible(inlineSliders[index], false);
    }
    if (viewport != nullptr) lv_obj_scroll_to_y(viewport, 0, LV_ANIM_OFF);
    pressedAction = -1;
    touchMoved = false;
    UiTheme::setVisible(container, false);
}

void UiTabbedMenuView_release() {
    if (container != nullptr) {
        closeInlineDropdowns();
        lv_obj_delete_async(container);
    }
    container = nullptr;
    viewport = nullptr;
    footerLabel = nullptr;
    for (int tab = 0; tab < MAX_TABS; tab++) {
        tabButtons[tab] = nullptr;
        tabLabels[tab] = nullptr;
        tabActiveBars[tab] = nullptr;
    }
    for (int item = 0; item < MAX_ITEMS; item++) {
        rows[item] = nullptr;
        rowLabels[item] = nullptr;
        itemEnabled[item] = true;
    }
    for (int index = 0; index < INLINE_DROPDOWN_MAX; index++) {
        inlineDropdowns[index] = nullptr;
        inlineDropdownItems[index] = -1;
        inlineDropdownActions[index] = 0;
    }
    for (int index = 0; index < INLINE_SLIDER_MAX; index++) {
        inlineSliders[index] = nullptr;
        inlineSliderItems[index] = -1;
        inlineSliderActions[index] = 0;
        inlineSliderSteps[index] = 1;
    }
    activeInlineDropdownCount = 0;
    activeInlineSliderCount = 0;
    updatingInlineDropdowns = false;
    updatingInlineSliders = false;
    visibleTabCount = 0;
    visibleItemCount = 0;
    selectedTabIndex = 0;
    selectedItemIndex = 0;
    activeTabIndex = -1;
    pressedAction = -1;
    touchMoved = false;
    touchStart = {0, 0};
}
