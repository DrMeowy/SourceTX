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
int savedScrollY[CATEGORY_CAPACITY] = {};
int workspaceMaxScrollY = 0;
bool categoryPaneFocused = false;

constexpr int ITEM_TEXT_CAPACITY = 64;
char activeItemText[ITEM_CAPACITY][ITEM_TEXT_CAPACITY] = {{0}};
bool activeItemFavorite[ITEM_CAPACITY] = {false};
char activeCategoryText[CATEGORY_CAPACITY][24] = {{0}};
char activeWorkspaceTitle[48] = "";
int rowItemIndices[ROW_POOL_SIZE] = {};
int styledRowItemIndices[ROW_POOL_SIZE] = {};
int8_t styledRowHighlights[ROW_POOL_SIZE] = {};
int8_t styledRowDividers[ROW_POOL_SIZE] = {};
int8_t styledRowThemes[ROW_POOL_SIZE] = {};
int8_t styledRowAccents[ROW_POOL_SIZE] = {};
int styledCategoryHighlight = -2;
int styledCategoryCount = -1;
int styledCategoryTheme = -1;
int styledCategoryAccent = -1;
int firstBoundIndex = -1;

bool categoryTouchActive = false;
int categoryTouchIndex = -1;
bool itemTouchActive = false;
bool itemTouchScrolled = false;
bool itemLongPressed = false;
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
    const int highlightedIndex = categoryTouchActive
        ? categoryTouchIndex
        : selectedCategoryIndex;
    const int theme = (int)UiTheme::mode();
    const int accent = (int)UiTheme::accentColor();
    if (styledCategoryHighlight == highlightedIndex &&
        styledCategoryCount == visibleCategoryCount &&
        styledCategoryTheme == theme &&
        styledCategoryAccent == accent) return;
    styledCategoryHighlight = highlightedIndex;
    styledCategoryCount = visibleCategoryCount;
    styledCategoryTheme = theme;
    styledCategoryAccent = accent;

    for (int index = 0; index < CATEGORY_CAPACITY; index++) {
        const bool visible = index < visibleCategoryCount;
        lv_obj_t *drawerRow = drawerRows[index];
        lv_obj_t *workspaceRow = workspaceCategoryRows[index];
        UiTheme::setVisible(drawerRow, visible);
        UiTheme::setVisible(workspaceRow, visible);
        if (!visible) continue;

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
    for (int slot = 0; slot < ROW_POOL_SIZE; slot++) {
        const int itemIndex = rowItemIndices[slot];
        if (itemIndex < 0 || itemIndex >= visibleItemCount) continue;
        const bool highlighted = itemIndex == highlightedIndex;
        const bool divider = itemIndex + 1 < visibleItemCount;
        const int8_t theme = (int8_t)UiTheme::mode();
        const int8_t accent = (int8_t)UiTheme::accentColor();
        if (styledRowItemIndices[slot] == itemIndex &&
            styledRowHighlights[slot] == (int8_t)highlighted &&
            styledRowDividers[slot] == (int8_t)divider &&
            styledRowThemes[slot] == theme &&
            styledRowAccents[slot] == accent) continue;
        styledRowItemIndices[slot] = itemIndex;
        styledRowHighlights[slot] = (int8_t)highlighted;
        styledRowDividers[slot] = (int8_t)divider;
        styledRowThemes[slot] = theme;
        styledRowAccents[slot] = accent;
        lv_obj_set_style_bg_color(
            workspaceRows[slot],
            highlighted ? UiTheme::surfaceSelected() : UiTheme::surface(),
            0
        );
        lv_obj_set_style_border_color(workspaceRows[slot], UiTheme::border(), 0);
        lv_obj_set_style_border_side(
            workspaceRows[slot],
            LV_BORDER_SIDE_BOTTOM,
            0
        );
        lv_obj_set_style_border_width(
            workspaceRows[slot],
            divider ? 1 : 0,
            0
        );
        lv_obj_set_style_text_color(
            workspaceLabels[slot],
            highlighted ? UiTheme::text() : UiTheme::muted(),
            0
        );
        lv_obj_set_style_text_color(
            workspaceChevrons[slot],
            highlighted ? UiTheme::accentSoft() : UiTheme::muted(),
            0
        );
        lv_obj_set_style_image_recolor(
            workspaceStars[slot], UiTheme::success(), 0);
        lv_obj_set_style_image_recolor_opa(
            workspaceStars[slot], LV_OPA_COVER, 0);
    }
}

bool replaceText(char *stored, size_t capacity, const char *value) {
    if (stored == nullptr || capacity == 0) return false;
    if (value == nullptr) value = "";
    if (strncmp(stored, value, capacity) == 0 &&
        strnlen(value, capacity) < capacity) return false;
    snprintf(stored, capacity, "%s", value);
    return true;
}

void applyFavoriteLayout(int slot, bool favorite) {
    if (slot < 0 || slot >= ROW_POOL_SIZE) return;
    constexpr int LABEL_X = 12;
    constexpr int FAVORITE_LABEL_X = 29;
    constexpr int LABEL_RIGHT_RESERVE = 72;
    const int labelX = favorite ? FAVORITE_LABEL_X : LABEL_X;
    lv_obj_align(workspaceLabels[slot], LV_ALIGN_LEFT_MID, labelX, 0);
    lv_obj_set_width(
        workspaceLabels[slot],
        LIST_WIDTH - LABEL_RIGHT_RESERVE - (labelX - LABEL_X)
    );
    UiTheme::setVisible(workspaceStars[slot], favorite);
}

void syncWorkspaceRows(bool force) {
    if (workspaceViewport == nullptr) return;
    int scrollY = lv_obj_get_scroll_y(workspaceViewport);
    if (scrollY < 0) scrollY = 0;
    if (scrollY > workspaceMaxScrollY) scrollY = workspaceMaxScrollY;

    int first = scrollY / ROW_HEIGHT;
    const int maximumFirst = visibleItemCount > ROW_POOL_SIZE
        ? visibleItemCount - ROW_POOL_SIZE
        : 0;
    if (first > maximumFirst) first = maximumFirst;
    if (!force && first == firstBoundIndex) return;
    firstBoundIndex = first;

    const int wantedEnd = first + ROW_POOL_SIZE < visibleItemCount
        ? first + ROW_POOL_SIZE
        : visibleItemCount;

    // Keep every row that is still inside the new window. When scrolling by one row this leaves seven objects
    // completely untouched and recycles only the object that has just moved offscreen.
    for (int itemIndex = first; itemIndex < wantedEnd; itemIndex++) {
        int mappedSlot = -1;
        for (int slot = 0; slot < ROW_POOL_SIZE; slot++) {
            if (rowItemIndices[slot] == itemIndex) {
                mappedSlot = slot;
                break;
            }
        }

        if (mappedSlot < 0) {
            for (int slot = 0; slot < ROW_POOL_SIZE; slot++) {
                const int mappedItem = rowItemIndices[slot];
                if (mappedItem < first || mappedItem >= wantedEnd) {
                    mappedSlot = slot;
                    break;
                }
            }
            if (mappedSlot < 0) continue;

            rowItemIndices[mappedSlot] = itemIndex;
            styledRowItemIndices[mappedSlot] = -2;
            styledRowHighlights[mappedSlot] = -1;
            styledRowDividers[mappedSlot] = -1;
            lv_obj_set_pos(
                workspaceRows[mappedSlot],
                0,
                itemIndex * ROW_HEIGHT
            );
            lv_label_set_text(
                workspaceLabels[mappedSlot],
                activeItemText[itemIndex]
            );
            applyFavoriteLayout(
                mappedSlot,
                activeItemFavorite[itemIndex]
            );
            if (lv_obj_has_flag(
                    workspaceRows[mappedSlot],
                    LV_OBJ_FLAG_HIDDEN
                )) {
                lv_obj_remove_flag(
                    workspaceRows[mappedSlot],
                    LV_OBJ_FLAG_HIDDEN
                );
            }
        } else if (force) {
            lv_label_set_text(
                workspaceLabels[mappedSlot],
                activeItemText[itemIndex]
            );
            applyFavoriteLayout(
                mappedSlot,
                activeItemFavorite[itemIndex]
            );
        }
    }

    // This is normally needed only for categories shorter than the pool.
    for (int slot = 0; slot < ROW_POOL_SIZE; slot++) {
        const int mappedItem = rowItemIndices[slot];
        if (mappedItem >= first && mappedItem < wantedEnd) continue;
        rowItemIndices[slot] = -1;
        styledRowItemIndices[slot] = -2;
        if (!lv_obj_has_flag(workspaceRows[slot], LV_OBJ_FLAG_HIDDEN)) {
            lv_obj_add_flag(workspaceRows[slot], LV_OBJ_FLAG_HIDDEN);
        }
    }
    styleItemRows();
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
    const bool alreadyActive =
        viewMode == VIEW_WORKSPACE && index == selectedCategoryIndex;
    if (index >= 0) selectedCategoryIndex = index;
    clearCategoryTouch();
    if (index >= 0 && !alreadyActive && activateCallback != nullptr) {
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
    const bool changed = index != selectedItemIndex;
    selectedItemIndex = index;
    itemTouchIndex = index;
    if (changed && focusCallback != nullptr) focusCallback(index);
    styleItemRows();
}

void clampWorkspaceScroll() {
    if (workspaceViewport == nullptr) return;
    const int scrollY = lv_obj_get_scroll_y(workspaceViewport);
    if (scrollY < 0) {
        lv_obj_scroll_to_y(workspaceViewport, 0, LV_ANIM_OFF);
    } else if (scrollY > workspaceMaxScrollY) {
        lv_obj_scroll_to_y(
            workspaceViewport,
            workspaceMaxScrollY,
            LV_ANIM_OFF
        );
    }
}

void handleItemInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_SCROLL) {
        // Rebind only when a complete row crosses the viewport boundary.  The
        // native LVGL scroll remains pixel-smooth between those boundaries.
        syncWorkspaceRows(false);
        return;
    }
    if (code == LV_EVENT_SCROLL_END) {
        // Elastic scrolling is disabled; this is only a final guard against a momentum endpoint outside the logical
        // list. Avoid fighting LVGL on every movement event, which previously caused duplicate redraws.
        clampWorkspaceScroll();
        syncWorkspaceRows(false);
        return;
    }
    if (
        code != LV_EVENT_PRESSED &&
        code != LV_EVENT_PRESSING &&
        code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST &&
        code != LV_EVENT_LONG_PRESSED &&
        code != LV_EVENT_LONG_PRESSED_REPEAT
    ) return;

    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr) return;
    lv_point_t point;
    lv_indev_get_point(indev, &point);

    if (code == LV_EVENT_PRESSED) {
        itemTouchActive = true;
        itemTouchScrolled = false;
        itemTouchStart = point;
        itemLongPressed = false;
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
    if (code == LV_EVENT_LONG_PRESSED) {
        if (itemTouchActive && !itemTouchScrolled && !itemLongPressed) {
            const int index = itemAtPoint(point);
            if (index >= 0) {
                itemLongPressed = true;
                if (activateCallback != nullptr) {
                    activateCallback(UI_SETTINGS_ACTION_ITEM_HOLD_BASE + index);
                }
            }
        }
        return;
    }
    if (code == LV_EVENT_LONG_PRESSED_REPEAT) {
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        clearItemTouch();
        itemLongPressed = false;
        return;
    }

    if (itemLongPressed) {
        clearItemTouch();
        itemLongPressed = false;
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
    if (scrollY < 0) scrollY = 0;
    if (scrollY > workspaceMaxScrollY) scrollY = workspaceMaxScrollY;
    savedScrollY[selectedCategoryIndex] = scrollY;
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
        if (replaceText(
                activeCategoryText[index],
                sizeof(activeCategoryText[index]),
                label
            )) {
            lv_label_set_text(drawerLabels[index], label);
            lv_label_set_text(workspaceCategoryLabels[index], label);
        }
    }
}

}  // namespace

void UiSettingsSplitView_begin(lv_obj_t *parent) {
    memset(activeCategoryText, 0, sizeof(activeCategoryText));
    memset(activeItemText, 0, sizeof(activeItemText));
    memset(activeItemFavorite, 0, sizeof(activeItemFavorite));
    activeWorkspaceTitle[0] = '\0';
    memset(rowItemIndices, -1, sizeof(rowItemIndices));
    memset(styledRowItemIndices, -2, sizeof(styledRowItemIndices));
    memset(styledRowHighlights, -1, sizeof(styledRowHighlights));
    memset(styledRowDividers, -1, sizeof(styledRowDividers));
    memset(styledRowThemes, -1, sizeof(styledRowThemes));
    memset(styledRowAccents, -1, sizeof(styledRowAccents));
    styledCategoryHighlight = -2;
    styledCategoryCount = -1;
    styledCategoryTheme = -1;
    styledCategoryAccent = -1;
    firstBoundIndex = -1;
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
    lv_anim_delete(drawerPanel, setDrawerY);
    lv_obj_set_y(drawerPanel, animate ? -WORKSPACE_HEIGHT : 0);
    UiTheme::setVisible(drawerOverlay, true);
    lv_obj_move_foreground(drawerOverlay);
    // Paint the dim layer before animating the rail.
    if (animate) lv_refr_now(nullptr);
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

    const char *title = categoryTitle != nullptr ? categoryTitle : "SETTINGS";
    if (replaceText(
            activeWorkspaceTitle,
            sizeof(activeWorkspaceTitle),
            title
        )) {
        lv_label_set_text(workspaceTitle, title);
    }
    for (int index = 0; index < ITEM_CAPACITY; index++) {
        const char *text = index < itemCount && items != nullptr &&
                items[index] != nullptr
            ? items[index]
            : "";
        const bool favorite = text[0] == '*' && text[1] == ' ';
        activeItemFavorite[index] = favorite;
        replaceText(
            activeItemText[index],
            sizeof(activeItemText[index]),
            favorite ? text + 2 : text
        );
    }
    const int contentHeight = itemCount * ROW_HEIGHT;
    workspaceMaxScrollY = contentHeight > LIST_VIEWPORT_HEIGHT
        ? contentHeight - LIST_VIEWPORT_HEIGHT
        : 0;
    lv_obj_set_height(
        workspaceSpacer,
        contentHeight > LIST_VIEWPORT_HEIGHT
            ? contentHeight
            : LIST_VIEWPORT_HEIGHT
    );
    styleCategoryRows();
    viewMode = VIEW_WORKSPACE;
    UiTheme::setVisible(drawerOverlay, false);
    UiTheme::setVisible(workspace, true);
    lv_obj_move_foreground(workspace);
    int restoredScrollY = savedScrollY[selectedCategoryIndex];
    if (restoredScrollY < 0) restoredScrollY = 0;
    if (restoredScrollY > workspaceMaxScrollY) {
        restoredScrollY = workspaceMaxScrollY;
    }
    lv_obj_scroll_to_y(workspaceViewport, restoredScrollY, LV_ANIM_OFF);
    firstBoundIndex = -1;
    syncWorkspaceRows(true);
    if (!categoryFocused) ensureItemVisible(selectedItem);
    syncWorkspaceRows(false);
}

bool UiSettingsSplitView_isDrawerVisible() {
    return
        viewMode == VIEW_DRAWER &&
        drawerOverlay != nullptr &&
        !lv_obj_has_flag(drawerOverlay, LV_OBJ_FLAG_HIDDEN);
}

void UiSettingsSplitView_resetNavigation() {
    for (int index = 0; index < CATEGORY_CAPACITY; index++) {
        savedScrollY[index] = 0;
    }
    selectedCategoryIndex = 0;
    selectedItemIndex = 0;
    visibleItemCount = 0;
    workspaceMaxScrollY = 0;
    firstBoundIndex = -1;
    categoryPaneFocused = true;
    categoryTouchActive = false;
    categoryTouchIndex = -1;
    itemTouchActive = false;
    itemTouchScrolled = false;
    itemTouchIndex = -1;
    if (workspaceViewport != nullptr) {
        lv_obj_scroll_to_y(workspaceViewport, 0, LV_ANIM_OFF);
    }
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

void UiSettingsSplitView_release() {
    UiSettingsSplitLayout::release();
    viewMode = VIEW_HIDDEN;
    categoryTouchActive = false;
    itemTouchActive = false;
    firstBoundIndex = -1;
}
