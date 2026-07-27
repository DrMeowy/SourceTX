#include "UiSettingsSplitView.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "DisplayConfig.h"
#include "UiSettingsSplitLayout.h"
#include "UiTheme.h"

namespace {

using namespace UiSettingsSplitLayout;

enum ViewMode : uint8_t {
    VIEW_HIDDEN = 0,
    VIEW_DRAWER,
    VIEW_WORKSPACE
};

UiSettingsSplitView_ActivateFn activateCallback = nullptr;
UiSettingsSplitView_FocusFn focusCallback = nullptr;

ViewMode viewMode = VIEW_HIDDEN;
int visibleCategoryCount = 0;
int selectedCategoryIndex = 0;
int selectedItemIndex = 0;
int visibleItemCount = 0;
int renderedCategoryIndex = -1;
int savedScrollY[CATEGORY_CAPACITY] = {0, 0, 0, 0};
bool categoryPaneFocused = false;

bool categoryTouchActive = false;
int categoryTouchIndex = -1;
bool itemTouchActive = false;
bool itemTouchScrolled = false;
int itemTouchIndex = -1;
lv_point_t itemTouchStart = {0, 0};

void compactCategoryLabel(
    const char *source,
    char *destination,
    size_t capacity
) {
    if (destination == nullptr || capacity == 0) return;
    if (source == nullptr) source = "";
    snprintf(destination, capacity, "%s", source);
    char *suffix = strstr(destination, " SETTINGS");
    if (suffix != nullptr) *suffix = '\0';
}

bool pointInside(lv_obj_t *object, const lv_point_t &point) {
    if (object == nullptr || lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) {
        return false;
    }
    lv_area_t area;
    lv_obj_get_coords(object, &area);
    return
        point.x >= area.x1 && point.x <= area.x2 &&
        point.y >= area.y1 && point.y <= area.y2;
}

int categoryAtPoint(const lv_point_t &point) {
    lv_obj_t **rows = viewMode == VIEW_DRAWER
        ? drawerRows
        : workspaceCategoryRows;
    for (int index = 0; index < visibleCategoryCount; index++) {
        if (pointInside(rows[index], point)) return index;
    }
    return -1;
}

void applyCategoryVisual(
    lv_obj_t *row,
    lv_obj_t *label,
    int index,
    bool highlighted
) {
    lv_obj_set_style_bg_color(
        row,
        highlighted ? UiTheme::surfaceSelected() : UiTheme::surface(),
        0
    );
    lv_obj_set_style_border_color(row, UiTheme::border(), 0);
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(
        row,
        index + 1 < visibleCategoryCount ? 1 : 0,
        0
    );
    lv_obj_set_style_text_color(
        label,
        highlighted ? UiTheme::text() : UiTheme::muted(),
        0
    );
}

void styleCategoryRows() {
    for (int index = 0; index < CATEGORY_CAPACITY; index++) {
        const bool visible = index < visibleCategoryCount;
        lv_obj_t *drawerRow = drawerRows[index];
        lv_obj_t *workspaceRow = workspaceCategoryRows[index];
        UiTheme::setVisible(drawerRow, visible);
        UiTheme::setVisible(workspaceRow, visible);
        if (!visible) continue;

        const int highlightedIndex = categoryTouchActive
            ? categoryTouchIndex
            : selectedCategoryIndex;
        const bool highlighted = index == highlightedIndex;

        applyCategoryVisual(
            drawerRow,
            drawerLabels[index],
            index,
            highlighted
        );
        applyCategoryVisual(
            workspaceRow,
            workspaceCategoryLabels[index],
            index,
            highlighted
        );
    }
}

void styleItemRows() {
    const int highlightedIndex = itemTouchActive
        ? itemTouchIndex
        : (categoryPaneFocused ? -1 : selectedItemIndex);
    for (int index = 0; index < ITEM_CAPACITY; index++) {
        const bool visible = index < visibleItemCount;
        UiTheme::setVisible(workspaceRows[index], visible);
        if (!visible) continue;
        const bool highlighted = index == highlightedIndex;
        lv_obj_set_style_bg_color(
            workspaceRows[index],
            highlighted ? UiTheme::surfaceSelected() : UiTheme::surface(),
            0
        );
        lv_obj_set_style_border_color(workspaceRows[index], UiTheme::border(), 0);
        lv_obj_set_style_border_side(
            workspaceRows[index],
            LV_BORDER_SIDE_BOTTOM,
            0
        );
        lv_obj_set_style_border_width(
            workspaceRows[index],
            index + 1 < visibleItemCount ? 1 : 0,
            0
        );
        lv_obj_set_style_text_color(
            workspaceLabels[index],
            highlighted ? UiTheme::text() : UiTheme::muted(),
            0
        );
        lv_obj_set_style_text_color(
            workspaceChevrons[index],
            highlighted ? UiTheme::accentSoft() : UiTheme::muted(),
            0
        );
    }
}

void clearCategoryTouch() {
    categoryTouchActive = false;
    categoryTouchIndex = -1;
    styleCategoryRows();
}

void handleCategoryInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (
        code != LV_EVENT_PRESSED &&
        code != LV_EVENT_PRESSING &&
        code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST
    ) return;

    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr) return;
    lv_point_t point;
    lv_indev_get_point(indev, &point);

    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        categoryTouchActive = true;
        const int index = categoryAtPoint(point);
        if (index != categoryTouchIndex) {
            categoryTouchIndex = index;
            styleCategoryRows();
        }
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        clearCategoryTouch();
        return;
    }

    const int index = categoryTouchActive ? categoryAtPoint(point) : -1;
    // The menu transition is queued for the next UI loop. Commit the visual
    // selection now so release cannot flash back to the old category first.
    if (index >= 0) selectedCategoryIndex = index;
    clearCategoryTouch();
    if (index >= 0 && activateCallback != nullptr) {
        activateCallback(UI_SETTINGS_ACTION_CATEGORY_BASE + index);
    }
}

int itemAtPoint(const lv_point_t &point) {
    if (workspaceViewport == nullptr || !pointInside(workspaceViewport, point)) {
        return -1;
    }
    lv_area_t area;
    lv_obj_get_coords(workspaceViewport, &area);
    int scrollY = lv_obj_get_scroll_y(workspaceViewport);
    if (scrollY < 0) scrollY = 0;
    const int contentY = (int)point.y - area.y1 + scrollY;
    const int index = contentY / ROW_HEIGHT;
    return index >= 0 && index < visibleItemCount ? index : -1;
}

void clearItemTouch() {
    itemTouchActive = false;
    itemTouchScrolled = false;
    itemTouchIndex = -1;
    styleItemRows();
}

void focusItem(int index) {
    if (index < 0 || index >= visibleItemCount) return;
    selectedItemIndex = index;
    itemTouchIndex = index;
    if (focusCallback != nullptr) focusCallback(index);
    styleItemRows();
}

void handleItemInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (
        code != LV_EVENT_PRESSED &&
        code != LV_EVENT_PRESSING &&
        code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST
    ) return;

    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr) return;
    lv_point_t point;
    lv_indev_get_point(indev, &point);

    if (code == LV_EVENT_PRESSED) {
        itemTouchActive = true;
        itemTouchScrolled = false;
        itemTouchStart = point;
        focusItem(itemAtPoint(point));
        return;
    }
    if (code == LV_EVENT_PRESSING) {
        const int deltaX = abs((int)point.x - (int)itemTouchStart.x);
        const int deltaY = abs((int)point.y - (int)itemTouchStart.y);
        if (deltaX >= 7 || deltaY >= 7) {
            if (!itemTouchScrolled) {
                itemTouchScrolled = true;
                itemTouchActive = false;
                itemTouchIndex = -1;
                styleItemRows();
            }
            return;
        }
        const int index = itemAtPoint(point);
        if (index >= 0 && index != itemTouchIndex) focusItem(index);
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        clearItemTouch();
        return;
    }

    const int index = itemTouchActive && !itemTouchScrolled
        ? itemAtPoint(point)
        : -1;
    clearItemTouch();
    if (index >= 0 && activateCallback != nullptr) activateCallback(index);
}

void handleShadeInput(lv_event_t *event) {
    if (
        lv_event_get_code(event) == LV_EVENT_RELEASED &&
        activateCallback != nullptr
    ) {
        activateCallback(UI_SETTINGS_ACTION_CLOSE);
    }
}

void setDrawerY(void *object, int32_t y) {
    lv_obj_set_y(static_cast<lv_obj_t *>(object), y);
}

void animateDrawerOpen() {
    if (drawerPanel == nullptr) return;
    lv_anim_t animation;
    lv_anim_init(&animation);
    lv_anim_set_var(&animation, drawerPanel);
    lv_anim_set_values(&animation, -WORKSPACE_HEIGHT, 0);
    lv_anim_set_duration(&animation, 150);
    lv_anim_set_exec_cb(&animation, setDrawerY);
    lv_anim_set_path_cb(&animation, lv_anim_path_ease_out);
    lv_anim_start(&animation);
}

void ensureItemVisible(int index) {
    if (workspaceViewport == nullptr || index < 0) return;
    const int top = index * ROW_HEIGHT;
    const int bottom = top + ROW_HEIGHT;
    int scrollY = lv_obj_get_scroll_y(workspaceViewport);
    if (scrollY < 0) scrollY = 0;
    if (top < scrollY) {
        lv_obj_scroll_to_y(workspaceViewport, top, LV_ANIM_OFF);
    } else if (bottom > scrollY + LIST_VIEWPORT_HEIGHT) {
        lv_obj_scroll_to_y(
            workspaceViewport,
            bottom - LIST_VIEWPORT_HEIGHT,
            LV_ANIM_OFF
        );
    }
}

void saveWorkspaceScroll() {
    if (
        viewMode != VIEW_WORKSPACE ||
        workspaceViewport == nullptr ||
        selectedCategoryIndex < 0 ||
        selectedCategoryIndex >= CATEGORY_CAPACITY
    ) return;
    int scrollY = lv_obj_get_scroll_y(workspaceViewport);
    savedScrollY[selectedCategoryIndex] = scrollY > 0 ? scrollY : 0;
}

void configureCategoryRows(
    const char *const categories[],
    int categoryCount
) {
    if (categoryCount < 0) categoryCount = 0;
    if (categoryCount > CATEGORY_CAPACITY) categoryCount = CATEGORY_CAPACITY;
    visibleCategoryCount = categoryCount;
    for (int index = 0; index < categoryCount; index++) {
        char label[24];
        compactCategoryLabel(
            categories != nullptr ? categories[index] : "",
            label,
            sizeof(label)
        );
        lv_label_set_text(drawerLabels[index], label);
        lv_label_set_text(workspaceCategoryLabels[index], label);
    }
}

}  // namespace

void UiSettingsSplitView_begin(lv_obj_t *parent) {
    UiSettingsSplitLayout::begin(
        parent,
        handleShadeInput,
        handleCategoryInput,
        handleItemInput
    );
    UiSettingsSplitView_hide();
}

void UiSettingsSplitView_setActivateCallback(
    UiSettingsSplitView_ActivateFn callback
) {
    activateCallback = callback;
}

void UiSettingsSplitView_setFocusCallback(
    UiSettingsSplitView_FocusFn callback
) {
    focusCallback = callback;
}

void UiSettingsSplitView_showDrawer(
    const char *const categories[],
    int categoryCount,
    int selectedCategory,
    bool animate
) {
    if (drawerOverlay == nullptr) return;
    if (selectedCategory < 0) selectedCategory = 0;
    if (selectedCategory >= categoryCount && categoryCount > 0) {
        selectedCategory = categoryCount - 1;
    }
    configureCategoryRows(categories, categoryCount);
    selectedCategoryIndex = selectedCategory;
    categoryPaneFocused = true;
    categoryTouchActive = false;
    categoryTouchIndex = -1;
    styleCategoryRows();

    viewMode = VIEW_DRAWER;
    UiTheme::setVisible(workspace, false);
    UiTheme::setVisible(drawerOverlay, true);
    lv_obj_move_foreground(drawerOverlay);
    lv_anim_delete(drawerPanel, setDrawerY);
    lv_obj_set_y(drawerPanel, animate ? -WORKSPACE_HEIGHT : 0);
    if (animate) animateDrawerOpen();
}

void UiSettingsSplitView_showWorkspace(
    const char *categoryTitle,
    const char *const categories[],
    int categoryCount,
    int selectedCategory,
    const char *const items[],
    int itemCount,
    int selectedItem,
    bool categoryFocused
) {
    if (workspace == nullptr) return;
    if (selectedCategory < 0) selectedCategory = 0;
    if (selectedCategory >= categoryCount && categoryCount > 0) {
        selectedCategory = categoryCount - 1;
    }
    if (itemCount < 0) itemCount = 0;
    if (itemCount > ITEM_CAPACITY) itemCount = ITEM_CAPACITY;
    if (selectedItem < 0) selectedItem = 0;
    if (selectedItem >= itemCount && itemCount > 0) selectedItem = itemCount - 1;

    configureCategoryRows(categories, categoryCount);
    selectedCategoryIndex = selectedCategory;
    selectedItemIndex = selectedItem;
    visibleItemCount = itemCount;
    categoryPaneFocused = categoryFocused;
    categoryTouchActive = false;
    categoryTouchIndex = -1;
    itemTouchActive = false;
    itemTouchScrolled = false;
    itemTouchIndex = -1;

    lv_label_set_text(
        workspaceTitle,
        categoryTitle != nullptr ? categoryTitle : "SETTINGS"
    );
    if (renderedCategoryIndex != selectedCategory) {
        for (int index = 0; index < itemCount; index++) {
            lv_label_set_text(
                workspaceLabels[index],
                items != nullptr && items[index] != nullptr ? items[index] : ""
            );
        }
        renderedCategoryIndex = selectedCategory;
    }
    const int contentHeight = itemCount * ROW_HEIGHT;
    lv_obj_set_height(
        workspaceSpacer,
        contentHeight > LIST_VIEWPORT_HEIGHT
            ? contentHeight
            : LIST_VIEWPORT_HEIGHT
    );
    for (int index = 0; index < ITEM_CAPACITY; index++) {
        lv_obj_set_pos(workspaceRows[index], 0, index * ROW_HEIGHT);
    }

    styleCategoryRows();
    styleItemRows();
    viewMode = VIEW_WORKSPACE;
    UiTheme::setVisible(drawerOverlay, false);
    UiTheme::setVisible(workspace, true);
    lv_obj_move_foreground(workspace);
    lv_obj_scroll_to_y(
        workspaceViewport,
        savedScrollY[selectedCategoryIndex],
        LV_ANIM_OFF
    );
    if (!categoryFocused) ensureItemVisible(selectedItem);
}

bool UiSettingsSplitView_isDrawerVisible() {
    return
        viewMode == VIEW_DRAWER &&
        drawerOverlay != nullptr &&
        !lv_obj_has_flag(drawerOverlay, LV_OBJ_FLAG_HIDDEN);
}

void UiSettingsSplitView_hide() {
    saveWorkspaceScroll();
    if (drawerPanel != nullptr) lv_anim_delete(drawerPanel, setDrawerY);
    categoryTouchActive = false;
    categoryTouchIndex = -1;
    itemTouchActive = false;
    itemTouchScrolled = false;
    itemTouchIndex = -1;
    UiTheme::setVisible(drawerOverlay, false);
    UiTheme::setVisible(workspace, false);
    viewMode = VIEW_HIDDEN;
}
