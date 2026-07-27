#include "UiMenuView.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "CrsfDeviceManager.h"
#include "DisplayConfig.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_20);

namespace {

constexpr int MAX_MENU_ITEMS = CRSF_PARAMETER_CACHE_MAX;
// UiMenuView_show() is called by many compact view functions that build their
// `const char *items[]` table on the stack. Scrolling continues after those
// functions return, so retaining that pointer table creates a use-after-return.
// Keep an owned snapshot for the lifetime of the visible menu instead.
constexpr int MENU_ITEM_TEXT_CAPACITY = 64;
// The full-height viewport shows just over six large-display rows. Eight
// reusable rows cover the visible area plus an overscan row while avoiding a
// 48-row LVGL object tree for ExpressLRS parameter lists.
constexpr int ROW_POOL_SIZE = 8;

lv_obj_t *container = nullptr;
lv_obj_t *subtitleLabel = nullptr;
lv_obj_t *footerLabel = nullptr;
lv_obj_t *positionLabel = nullptr;
lv_obj_t *viewport = nullptr;
lv_obj_t *contentSpacer = nullptr;
lv_obj_t *rowCards[ROW_POOL_SIZE] = {nullptr};
lv_obj_t *rowLabels[ROW_POOL_SIZE] = {nullptr};
lv_obj_t *rowValueLabels[ROW_POOL_SIZE] = {nullptr};
lv_obj_t *rowChevrons[ROW_POOL_SIZE] = {nullptr};
int rowItemIndices[ROW_POOL_SIZE] = {-1, -1, -1, -1, -1, -1, -1, -1};

char activeItemText[MAX_MENU_ITEMS][MENU_ITEM_TEXT_CAPACITY] = {{0}};
int activeItemCount = 0;
int physicalSelectedIndex = 0;
int previousSelectedIndex = -1;
int firstBoundIndex = -1;
int touchHighlightedIndex = -1;
bool touchActive = false;
bool touchScrolled = false;
lv_point_t touchStartPoint = {0, 0};
char previousTitle[48] = "";
char previousSubtitle[48] = "";
char previousFooter[64] = "";
char previousPosition[16] = "";
UiMenuView_ActivateFn activateCallback = nullptr;
UiMenuView_FocusFn focusCallback = nullptr;

#if DISPLAY_CLASS_SMALL
constexpr int MARGIN = 4;
constexpr int TITLE_Y = 1;
constexpr int VIEWPORT_Y = 16;
constexpr int FOOTER_HEIGHT = 10;
constexpr int ROW_HEIGHT = 29;
constexpr int ROW_GAP = 0;
#else
constexpr int MARGIN = 8;
constexpr int TITLE_Y = 6;
constexpr int VIEWPORT_Y = 32;
constexpr int FOOTER_HEIGHT = 20;
constexpr int ROW_HEIGHT = 38;
constexpr int ROW_GAP = 0;
#endif

constexpr int ROW_STRIDE = ROW_HEIGHT + ROW_GAP;
constexpr int VIEW_HEIGHT = DISPLAY_HEIGHT - UI_CONTENT_Y;
constexpr int VIEWPORT_HEIGHT =
    VIEW_HEIGHT - VIEWPORT_Y - FOOTER_HEIGHT;

bool storedTextEquals(
    const char *stored,
    size_t capacity,
    const char *source
) {
    if (stored == nullptr || capacity == 0) return false;
    if (source == nullptr) source = "";
    size_t length = 0;
    while (source[length] != '\0' && length + 1 < capacity) length++;
    return stored[length] == '\0' && memcmp(stored, source, length) == 0;
}

bool updateStoredText(
    char *stored,
    size_t capacity,
    const char *source
) {
    if (source == nullptr) source = "";
    if (storedTextEquals(stored, capacity, source)) return false;
    snprintf(stored, capacity, "%s", source);
    return true;
}

int itemAtPoint(const lv_point_t &point) {
    if (viewport == nullptr || activeItemCount <= 0) return -1;
    lv_area_t area;
    lv_obj_get_coords(viewport, &area);
    if (
        point.x < area.x1 || point.x > area.x2 ||
        point.y < area.y1 || point.y > area.y2
    ) return -1;

    int scrollY = lv_obj_get_scroll_y(viewport);
    if (scrollY < 0) scrollY = 0;
    const int contentY = (int)point.y - area.y1 + scrollY;
    const int itemIndex = contentY / ROW_STRIDE;
    return itemIndex >= 0 && itemIndex < activeItemCount
        ? itemIndex
        : -1;
}

void applyRowVisual(int slot) {
    const int itemIndex = rowItemIndices[slot];
    if (itemIndex < 0) return;
    const int highlightedIndex = touchActive
        ? touchHighlightedIndex
        : physicalSelectedIndex;
    const bool highlighted = itemIndex == highlightedIndex;

    lv_obj_set_style_bg_color(
        rowCards[slot],
        highlighted ? UiTheme::surfaceSelected() : UiTheme::surface(),
        0
    );
    lv_obj_set_style_bg_opa(rowCards[slot], LV_OPA_COVER, 0);
    lv_obj_set_style_radius(rowCards[slot], 0, 0);
    lv_obj_set_style_border_color(rowCards[slot], UiTheme::border(), 0);
    lv_obj_set_style_border_side(rowCards[slot], LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(
        rowCards[slot],
        itemIndex + 1 < activeItemCount ? 1 : 0,
        0
    );
    lv_obj_set_style_text_color(
        rowLabels[slot],
        UiTheme::text(),
        0
    );
    lv_obj_set_style_text_color(
        rowValueLabels[slot],
        highlighted ? UiTheme::accentSoft() : UiTheme::muted(),
        0
    );
    lv_obj_set_style_text_color(
        rowChevrons[slot],
        highlighted ? UiTheme::accentSoft() : UiTheme::muted(),
        0
    );
}

void splitRowText(
    const char *source,
    char *label,
    size_t labelSize,
    char *value,
    size_t valueSize
) {
    if (label == nullptr || labelSize == 0 || value == nullptr || valueSize == 0) {
        return;
    }
    label[0] = '\0';
    value[0] = '\0';
    if (source == nullptr) return;
    const char *separator = strstr(source, "  ");
    if (separator == nullptr) {
        snprintf(label, labelSize, "%s", source);
        return;
    }
    size_t labelLength = (size_t)(separator - source);
    while (*separator == ' ') separator++;
    if (labelLength >= labelSize) labelLength = labelSize - 1;
    memcpy(label, source, labelLength);
    label[labelLength] = '\0';
    snprintf(value, valueSize, "%s", separator);
}

void refreshRowVisuals() {
    for (int slot = 0; slot < ROW_POOL_SIZE; slot++) {
        if (rowItemIndices[slot] >= 0) applyRowVisual(slot);
    }
}

void syncVisibleRows(bool force) {
    if (viewport == nullptr) return;
    int scrollY = lv_obj_get_scroll_y(viewport);
    if (scrollY < 0) scrollY = 0;
    int first = (scrollY / ROW_STRIDE) - 1;
    if (first < 0) first = 0;
    if (!force && first == firstBoundIndex) return;
    firstBoundIndex = first;

    for (int slot = 0; slot < ROW_POOL_SIZE; slot++) {
        const int itemIndex = first + slot;
        const bool populated =
            itemIndex >= 0 &&
            itemIndex < activeItemCount;
        rowItemIndices[slot] = populated ? itemIndex : -1;
        UiTheme::setVisible(rowCards[slot], populated);
        if (!populated) continue;

        lv_obj_set_pos(rowCards[slot], 0, itemIndex * ROW_STRIDE);
        char label[MENU_ITEM_TEXT_CAPACITY];
        char value[MENU_ITEM_TEXT_CAPACITY];
        splitRowText(
            activeItemText[itemIndex],
            label, sizeof(label),
            value, sizeof(value)
        );
        lv_label_set_text(rowLabels[slot], label);
        lv_label_set_text(rowValueLabels[slot], value);
        UiTheme::setVisible(rowValueLabels[slot], value[0] != '\0');
        UiTheme::setVisible(rowChevrons[slot], value[0] == '\0');
        applyRowVisual(slot);
    }
}

void handleViewportScroll(lv_event_t *) {
    syncVisibleRows(false);
}

void clearTouchHighlight() {
    const bool visualChanged = touchActive || touchHighlightedIndex >= 0;
    touchActive = false;
    touchScrolled = false;
    touchHighlightedIndex = -1;
    if (visualChanged) refreshRowVisuals();
}

void focusTouchedItem(int itemIndex) {
    if (itemIndex < 0 || itemIndex >= activeItemCount) return;
    const bool changed = itemIndex != physicalSelectedIndex;
    physicalSelectedIndex = itemIndex;
    touchHighlightedIndex = itemIndex;
    if (changed && focusCallback != nullptr) focusCallback(itemIndex);
    char position[16];
    snprintf(position, sizeof(position), "%d/%d", itemIndex + 1, activeItemCount);
    lv_label_set_text(positionLabel, position);
    refreshRowVisuals();
}

void handleRowInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (
        code != LV_EVENT_PRESSED &&
        code != LV_EVENT_PRESSING &&
        code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST
    ) {
        return;
    }

    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr) return;
    lv_point_t point;
    lv_indev_get_point(indev, &point);

    if (code == LV_EVENT_PRESSED) {
        touchActive = true;
        touchScrolled = false;
        touchStartPoint = point;
        const int itemIndex = itemAtPoint(point);
        if (itemIndex >= 0) focusTouchedItem(itemIndex);
        return;
    }

    if (code == LV_EVENT_PRESSING) {
        const int deltaX = abs((int)point.x - (int)touchStartPoint.x);
        const int deltaY = abs((int)point.y - (int)touchStartPoint.y);
        if (deltaX >= 7 || deltaY >= 7) {
            // Cancel the press visual only once. The previous implementation
            // repainted every pooled row on every 10 ms touch sample while a
            // list was moving, which made these pages much heavier than an
            // LVGL-native dropdown.
            if (!touchScrolled) {
                touchScrolled = true;
                touchActive = false;
                touchHighlightedIndex = -1;
                refreshRowVisuals();
            }
            return;
        }
        const int itemIndex = itemAtPoint(point);
        if (itemIndex >= 0 && itemIndex != touchHighlightedIndex) {
            focusTouchedItem(itemIndex);
        }
        return;
    }

    if (code == LV_EVENT_PRESS_LOST) {
        clearTouchHighlight();
        return;
    }

    const bool canActivate =
        touchActive &&
        !touchScrolled;
    const int itemIndex = canActivate ? itemAtPoint(point) : -1;
    clearTouchHighlight();
    if (itemIndex >= 0 && activateCallback != nullptr) {
        activateCallback(itemIndex);
    }
}

void ensureSelectionVisible(int selectedIndex) {
    if (viewport == nullptr || selectedIndex < 0) return;
    const int top = selectedIndex * ROW_STRIDE;
    const int bottom = top + ROW_HEIGHT;
    int scrollY = lv_obj_get_scroll_y(viewport);
    if (scrollY < 0) scrollY = 0;
    if (top < scrollY) {
        lv_obj_scroll_to_y(viewport, top, LV_ANIM_OFF);
    } else if (bottom > scrollY + VIEWPORT_HEIGHT) {
        lv_obj_scroll_to_y(
            viewport,
            bottom - VIEWPORT_HEIGHT,
            LV_ANIM_OFF
        );
    }
}

}  // namespace

void UiMenuView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DISPLAY_WIDTH, VIEW_HEIGHT);

    subtitleLabel = lv_label_create(container);
    footerLabel = lv_label_create(container);
    positionLabel = lv_label_create(container);

    const lv_font_t *rowFont = UiTheme::bodyFont();

    lv_obj_set_style_text_font(subtitleLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(subtitleLabel, UiTheme::muted(), 0);
    lv_obj_align(subtitleLabel, LV_ALIGN_TOP_RIGHT, -MARGIN, TITLE_Y);

    lv_obj_set_style_text_font(footerLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(footerLabel, UiTheme::muted(), 0);
    lv_obj_set_width(footerLabel, DISPLAY_WIDTH - (MARGIN * 2) - 38);
    lv_label_set_long_mode(footerLabel, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(footerLabel, LV_ALIGN_BOTTOM_LEFT, MARGIN, -1);

    lv_obj_set_style_text_font(positionLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(positionLabel, UiTheme::accentSoft(), 0);
    lv_obj_align(positionLabel, LV_ALIGN_BOTTOM_RIGHT, -MARGIN, -1);

    viewport = UiTheme::createPanel(container, UiTheme::background());
    lv_obj_set_pos(viewport, MARGIN, VIEWPORT_Y);
    lv_obj_set_size(viewport, DISPLAY_WIDTH - MARGIN * 2, VIEWPORT_HEIGHT);
    lv_obj_add_flag(viewport, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(viewport, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    lv_obj_add_flag(viewport, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(viewport, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(viewport, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(viewport, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_pad_all(viewport, 0, 0);
    UiTheme::styleCard(viewport, false);
    lv_obj_set_style_clip_corner(viewport, true, 0);
    lv_obj_add_event_cb(viewport, handleRowInput, LV_EVENT_ALL, nullptr);

    contentSpacer = lv_obj_create(viewport);
    lv_obj_set_pos(contentSpacer, 0, 0);
    lv_obj_set_size(contentSpacer, 1, VIEWPORT_HEIGHT);
    lv_obj_set_style_bg_opa(contentSpacer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(contentSpacer, 0, 0);
    lv_obj_set_style_pad_all(contentSpacer, 0, 0);
    lv_obj_clear_flag(contentSpacer, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(contentSpacer, LV_OBJ_FLAG_SCROLLABLE);

    const int rowWidth = DISPLAY_WIDTH - MARGIN * 2;
    for (int slot = 0; slot < ROW_POOL_SIZE; slot++) {
        rowCards[slot] = UiTheme::createPanel(viewport, UiTheme::surface());
        lv_obj_set_size(rowCards[slot], rowWidth, ROW_HEIGHT);
        lv_obj_set_style_radius(rowCards[slot], 0, 0);
        lv_obj_clear_flag(rowCards[slot], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(rowCards[slot], LV_OBJ_FLAG_SCROLL_ON_FOCUS);

        rowLabels[slot] = lv_label_create(rowCards[slot]);
        lv_obj_set_style_text_font(rowLabels[slot], rowFont, 0);
        lv_obj_set_width(
            rowLabels[slot], DISPLAY_CLASS_SMALL ? 60 : 200
        );
        lv_label_set_long_mode(rowLabels[slot], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_align(
            rowLabels[slot], LV_ALIGN_LEFT_MID,
            DISPLAY_CLASS_SMALL ? 9 : 12, 0
        );

        rowValueLabels[slot] = lv_label_create(rowCards[slot]);
        lv_obj_set_style_text_font(rowValueLabels[slot], rowFont, 0);
        lv_obj_set_width(
            rowValueLabels[slot], DISPLAY_CLASS_SMALL ? 62 : 220
        );
        lv_label_set_long_mode(rowValueLabels[slot], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(
            rowValueLabels[slot], LV_TEXT_ALIGN_RIGHT, 0
        );
        lv_obj_align(
            rowValueLabels[slot], LV_ALIGN_RIGHT_MID,
            DISPLAY_CLASS_SMALL ? -6 : -12, 0
        );

        rowChevrons[slot] = lv_label_create(rowCards[slot]);
        lv_obj_set_style_text_font(rowChevrons[slot], rowFont, 0);
        lv_label_set_text(rowChevrons[slot], LV_SYMBOL_RIGHT);
        lv_obj_align(rowChevrons[slot], LV_ALIGN_RIGHT_MID, -6, 0);
        UiTheme::setVisible(rowCards[slot], false);
    }

    lv_obj_add_event_cb(viewport, handleViewportScroll, LV_EVENT_SCROLL, nullptr);
    UiMenuView_hide();
}

void UiMenuView_setActivateCallback(UiMenuView_ActivateFn callback) {
    activateCallback = callback;
}

void UiMenuView_setFocusCallback(UiMenuView_FocusFn callback) {
    focusCallback = callback;
}

void UiMenuView_show(
    const char *title,
    const char *subtitle,
    const char *const items[],
    int itemCount,
    int selectedIndex,
    const char *footer
) {
    if (container == nullptr) return;
    if (itemCount < 0) itemCount = 0;
    if (itemCount > MAX_MENU_ITEMS) itemCount = MAX_MENU_ITEMS;
    if (selectedIndex < 0) selectedIndex = 0;
    if (selectedIndex >= itemCount && itemCount > 0) selectedIndex = itemCount - 1;

    bool contentChanged = activeItemCount != itemCount;
    for (int index = 0; index < itemCount; index++) {
        const char *item = items != nullptr && items[index] != nullptr
            ? items[index]
            : "";
        contentChanged = updateStoredText(
            activeItemText[index],
            sizeof(activeItemText[index]),
            item
        ) || contentChanged;
    }
    activeItemCount = itemCount;
    physicalSelectedIndex = selectedIndex;

    const char *safeTitle = title != nullptr ? title : "";
    const bool screenChanged = updateStoredText(
        previousTitle,
        sizeof(previousTitle),
        safeTitle
    );
    const bool subtitleChanged = updateStoredText(
        previousSubtitle,
        sizeof(previousSubtitle),
        subtitle
    );
    const bool footerChanged = updateStoredText(
        previousFooter,
        sizeof(previousFooter),
        footer
    );
    if (screenChanged) {
        touchActive = false;
        touchScrolled = false;
        touchHighlightedIndex = -1;
        previousSelectedIndex = -1;
        lv_obj_scroll_to_y(viewport, 0, LV_ANIM_OFF);
    } else if (contentChanged) {
        // The visible rows changed under this view. Cancel an in-flight touch
        // so a release cannot activate a different item at the old position.
        clearTouchHighlight();
    }

    if (screenChanged || contentChanged) {
        const int contentHeight = itemCount > 0
            ? itemCount * ROW_STRIDE - ROW_GAP
            : VIEWPORT_HEIGHT;
        lv_obj_set_height(
            contentSpacer,
            contentHeight > VIEWPORT_HEIGHT ? contentHeight : VIEWPORT_HEIGHT
        );
    }

    if (subtitleChanged) lv_label_set_text(subtitleLabel, previousSubtitle);
    if (footerChanged) lv_label_set_text(footerLabel, previousFooter);
    char position[16];
    if (itemCount > 0) {
        snprintf(position, sizeof(position), "%d/%d", selectedIndex + 1, itemCount);
    } else {
        position[0] = '\0';
    }
    if (updateStoredText(previousPosition, sizeof(previousPosition), position)) {
        lv_label_set_text(positionLabel, previousPosition);
    }

    const bool selectionChanged = selectedIndex != previousSelectedIndex;
    if (itemCount > 0 && selectionChanged) {
        ensureSelectionVisible(selectedIndex);
    }
    previousSelectedIndex = selectedIndex;
    if (screenChanged || contentChanged) {
        firstBoundIndex = -1;
        syncVisibleRows(true);
    } else if (selectionChanged) {
        refreshRowVisuals();
    }
    UiTheme::setVisible(container, true);
}

void UiMenuView_hide() {
    clearTouchHighlight();
    UiTheme::setVisible(container, false);
}
