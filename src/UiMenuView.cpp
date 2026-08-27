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
// Own menu labels because callers often provide stack arrays.
constexpr int MENU_ITEM_TEXT_CAPACITY = 64;
// The full-height viewport shows just over six large-display rows. Eight reusable rows cover the visible
// area plus an overscan row while avoiding a 48-row LVGL object tree for ExpressLRS parameter lists.
constexpr int ROW_POOL_SIZE = 8;
// Twelve reusable dropdowns cover the visible ELRS menu.
constexpr int INLINE_DROPDOWN_MAX = 12;
constexpr int INLINE_SLIDER_MAX = 2;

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
lv_obj_t *inlineDropdowns[INLINE_DROPDOWN_MAX] = {nullptr};
int inlineDropdownItems[INLINE_DROPDOWN_MAX] = {0};
int inlineDropdownActions[INLINE_DROPDOWN_MAX] = {0};
int activeInlineDropdownCount = 0;
bool updatingInlineDropdowns = false;
lv_obj_t *inlineSliders[INLINE_SLIDER_MAX] = {nullptr};
int inlineSliderItems[INLINE_SLIDER_MAX] = {-1, -1};
int inlineSliderActions[INLINE_SLIDER_MAX] = {0, 0};
int inlineSliderSteps[INLINE_SLIDER_MAX] = {1, 1};
int activeInlineSliderCount = 0;
bool updatingInlineSliders = false;
int rowItemIndices[ROW_POOL_SIZE] = {-1, -1, -1, -1, -1, -1, -1, -1};
int styledRowItemIndices[ROW_POOL_SIZE] = {-2, -2, -2, -2, -2, -2, -2, -2};
int8_t styledRowHighlights[ROW_POOL_SIZE] = {-1, -1, -1, -1, -1, -1, -1, -1};
int8_t styledRowDividers[ROW_POOL_SIZE] = {-1, -1, -1, -1, -1, -1, -1, -1};
int8_t styledRowThemes[ROW_POOL_SIZE] = {-1, -1, -1, -1, -1, -1, -1, -1};
int8_t styledRowAccents[ROW_POOL_SIZE] = {-1, -1, -1, -1, -1, -1, -1, -1};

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
int viewHeight() { return DisplayConfig_height() - UI_CONTENT_Y; }
int viewportHeight() {
    return viewHeight() - VIEWPORT_Y - FOOTER_HEIGHT;
}
constexpr int INLINE_DROPDOWN_HEIGHT = DISPLAY_CLASS_SMALL ? 25 : 30;
constexpr int INLINE_SLIDER_HEIGHT = DISPLAY_CLASS_SMALL ? 12 : 16;

void focusTouchedItem(int itemIndex);

int inlineDropdownIndexForItem(int itemIndex) {
    for (int index = 0; index < activeInlineDropdownCount; index++) {
        if (inlineDropdownItems[index] == itemIndex) return index;
    }
    return -1;
}

int inlineSliderIndexForItem(int itemIndex) {
    for (int index = 0; index < activeInlineSliderCount; index++) {
        if (inlineSliderItems[index] == itemIndex) return index;
    }
    return -1;
}

void closeInlineDropdowns() {
    for (int index = 0; index < activeInlineDropdownCount; index++) {
        if (inlineDropdowns[index] != nullptr) {
            lv_dropdown_close(inlineDropdowns[index]);
        }
    }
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
    lv_obj_set_style_pad_left(dropdown, 9, 0);
    lv_obj_set_style_pad_right(dropdown, 8, 0);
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
    const int dropdownIndex = (int)(intptr_t)lv_event_get_user_data(event);
    if (dropdownIndex < 0 ||
        dropdownIndex >= activeInlineDropdownCount) return;
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        const int itemIndex = inlineDropdownItems[dropdownIndex];
        focusTouchedItem(itemIndex);
    } else if (code == LV_EVENT_VALUE_CHANGED &&
        !updatingInlineDropdowns && activateCallback != nullptr) {
        activateCallback(
            inlineDropdownActions[dropdownIndex] +
            (int)lv_dropdown_get_selected(inlineDropdowns[dropdownIndex]));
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
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        focusTouchedItem(inlineSliderItems[index]);
        return;
    }
    // Let LVGL track slider drags without rebuilding the page per pixel.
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
    const bool divider = itemIndex + 1 < activeItemCount;
    const int8_t theme = (int8_t)UiTheme::mode();
    const int8_t accent = (int8_t)UiTheme::accentColor();
    if (styledRowItemIndices[slot] == itemIndex &&
        styledRowHighlights[slot] == (int8_t)highlighted &&
        styledRowDividers[slot] == (int8_t)divider &&
        styledRowThemes[slot] == theme &&
        styledRowAccents[slot] == accent) return;
    styledRowItemIndices[slot] = itemIndex;
    styledRowHighlights[slot] = (int8_t)highlighted;
    styledRowDividers[slot] = (int8_t)divider;
    styledRowThemes[slot] = theme;
    styledRowAccents[slot] = accent;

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
        divider ? 1 : 0,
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
        const int previousItemIndex = rowItemIndices[slot];
        rowItemIndices[slot] = populated ? itemIndex : -1;
        if (rowItemIndices[slot] != previousItemIndex) {
            styledRowItemIndices[slot] = -2;
        }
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
        const bool hasControl =
            inlineDropdownIndexForItem(itemIndex) >= 0 ||
            inlineSliderIndexForItem(itemIndex) >= 0;
        lv_label_set_text(rowLabels[slot], label);
        lv_label_set_text(rowValueLabels[slot], value);
        UiTheme::setVisible(
            rowValueLabels[slot], !hasControl && value[0] != '\0');
        UiTheme::setVisible(
            rowChevrons[slot], !hasControl && value[0] == '\0');
        applyRowVisual(slot);
    }
}

void handleViewportScroll(lv_event_t *) {
    if (viewport == nullptr) return;
    closeInlineDropdowns();
    const int maximum = activeItemCount * ROW_STRIDE > viewportHeight()
        ? activeItemCount * ROW_STRIDE - viewportHeight()
        : 0;
    const int scrollY = lv_obj_get_scroll_y(viewport);
    if (scrollY < 0) {
        lv_obj_scroll_to_y(viewport, 0, LV_ANIM_OFF);
    } else if (scrollY > maximum) {
        lv_obj_scroll_to_y(viewport, maximum, LV_ANIM_OFF);
    }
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
    if (updateStoredText(previousPosition, sizeof(previousPosition), position)) {
        lv_label_set_text(positionLabel, previousPosition);
    }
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
        // A press handled by the list itself is outside any detached dropdown
        // list. Close stale selectors before starting the next gesture.
        closeInlineDropdowns();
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
            // Cancel the press visual once when scrolling begins.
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
    } else if (bottom > scrollY + viewportHeight()) {
        lv_obj_scroll_to_y(
            viewport,
            bottom - viewportHeight(),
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
    lv_obj_set_size(container, DisplayConfig_width(), viewHeight());
    lv_obj_add_flag(container, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        container, handleContainerPress, LV_EVENT_PRESSED, nullptr);

    subtitleLabel = lv_label_create(container);
    footerLabel = lv_label_create(container);
    positionLabel = lv_label_create(container);

    const lv_font_t *rowFont = UiTheme::bodyFont();

    lv_obj_set_style_text_font(subtitleLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(subtitleLabel, UiTheme::muted(), 0);
    lv_obj_align(subtitleLabel, LV_ALIGN_TOP_RIGHT, -MARGIN, TITLE_Y);

    lv_obj_set_style_text_font(footerLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(footerLabel, UiTheme::muted(), 0);
    lv_obj_set_width(footerLabel,
        DisplayConfig_width() - (MARGIN * 2) - 38);
    lv_label_set_long_mode(footerLabel, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(footerLabel, LV_ALIGN_BOTTOM_LEFT, MARGIN, -1);

    lv_obj_set_style_text_font(positionLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(positionLabel, UiTheme::accentSoft(), 0);
    lv_obj_align(positionLabel, LV_ALIGN_BOTTOM_RIGHT, -MARGIN, -1);

    viewport = UiTheme::createPanel(container, UiTheme::background());
    lv_obj_set_pos(viewport, MARGIN, VIEWPORT_Y);
    lv_obj_set_size(viewport,
        DisplayConfig_width() - MARGIN * 2, viewportHeight());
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
    lv_obj_set_size(contentSpacer, 1, viewportHeight());
    lv_obj_set_style_bg_opa(contentSpacer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(contentSpacer, 0, 0);
    lv_obj_set_style_pad_all(contentSpacer, 0, 0);
    lv_obj_clear_flag(contentSpacer, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(contentSpacer, LV_OBJ_FLAG_SCROLLABLE);

    const int rowWidth = DisplayConfig_width() - MARGIN * 2;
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

    lv_obj_add_event_cb(viewport, handleViewportScroll, LV_EVENT_SCROLL, nullptr);
    UiMenuView_hide();
}

void UiMenuView_setActivateCallback(UiMenuView_ActivateFn callback) {
    activateCallback = callback;
}

void UiMenuView_setFocusCallback(UiMenuView_FocusFn callback) {
    focusCallback = callback;
}

void UiMenuView_showWithControls(
    const char *title,
    const char *subtitle,
    const char *const items[],
    int itemCount,
    int selectedIndex,
    const char *footer,
    const UiInlineDropdownSpec dropdownSpecs[],
    int dropdownCount,
    const UiInlineSliderSpec sliderSpecs[],
    int sliderCount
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

    if (dropdownCount < 0) dropdownCount = 0;
    if (dropdownCount > INLINE_DROPDOWN_MAX) {
        dropdownCount = INLINE_DROPDOWN_MAX;
    }
    activeInlineDropdownCount = dropdownCount;
    updatingInlineDropdowns = true;
    const int rowWidth = DisplayConfig_width() - MARGIN * 2;
    for (int index = 0; index < INLINE_DROPDOWN_MAX; index++) {
        const bool visible = index < activeInlineDropdownCount &&
            dropdownSpecs != nullptr &&
            dropdownSpecs[index].itemIndex >= 0 &&
            dropdownSpecs[index].itemIndex < itemCount;
        UiTheme::setVisible(inlineDropdowns[index], visible);
        if (!visible) {
            inlineDropdownItems[index] = -1;
            lv_dropdown_close(inlineDropdowns[index]);
            continue;
        }
        const UiInlineDropdownSpec &spec = dropdownSpecs[index];
        inlineDropdownItems[index] = spec.itemIndex;
        inlineDropdownActions[index] = spec.actionBase;
        const int width = constrain(
            spec.width,
            DISPLAY_CLASS_SMALL ? 70 : 110,
            DISPLAY_CLASS_SMALL ? rowWidth - 54 : rowWidth - 170);
        lv_obj_set_width(inlineDropdowns[index], width);
        lv_obj_set_height(inlineDropdowns[index], INLINE_DROPDOWN_HEIGHT);
        lv_obj_set_pos(
            inlineDropdowns[index],
            rowWidth - width - (DISPLAY_CLASS_SMALL ? 4 : 8),
            spec.itemIndex * ROW_STRIDE +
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
            sliderSpecs[index].itemIndex < itemCount;
        UiTheme::setVisible(inlineSliders[index], visible);
        if (!visible) {
            inlineSliderItems[index] = -1;
            continue;
        }
        const UiInlineSliderSpec &spec = sliderSpecs[index];
        inlineSliderItems[index] = spec.itemIndex;
        inlineSliderActions[index] = spec.actionBase;
        inlineSliderSteps[index] = spec.step > 0 ? spec.step : 1;
        const int width = constrain(
            spec.width,
            DISPLAY_CLASS_SMALL ? 68 : 110,
            DISPLAY_CLASS_SMALL ? rowWidth - 54 : rowWidth - 170);
        lv_obj_set_width(inlineSliders[index], width);
        lv_obj_set_height(inlineSliders[index], INLINE_SLIDER_HEIGHT);
        lv_obj_set_pos(
            inlineSliders[index],
            rowWidth - width - (DISPLAY_CLASS_SMALL ? 7 : 13),
            spec.itemIndex * ROW_STRIDE +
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
            : viewportHeight();
        lv_obj_set_height(
            contentSpacer,
            contentHeight > viewportHeight()
                ? contentHeight : viewportHeight()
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

void UiMenuView_showWithDropdowns(
    const char *title,
    const char *subtitle,
    const char *const items[],
    int itemCount,
    int selectedIndex,
    const char *footer,
    const UiInlineDropdownSpec dropdownSpecs[],
    int dropdownCount
) {
    UiMenuView_showWithControls(
        title, subtitle, items, itemCount, selectedIndex, footer,
        dropdownSpecs, dropdownCount, nullptr, 0);
}

void UiMenuView_show(
    const char *title,
    const char *subtitle,
    const char *const items[],
    int itemCount,
    int selectedIndex,
    const char *footer
) {
    UiMenuView_showWithDropdowns(
        title, subtitle, items, itemCount, selectedIndex, footer, nullptr, 0);
}

void UiMenuView_updateItemText(int itemIndex, const char *text) {
    if (
        itemIndex < 0 || itemIndex >= activeItemCount ||
        !updateStoredText(
            activeItemText[itemIndex],
            sizeof(activeItemText[itemIndex]),
            text
        )
    ) return;
    for (int slot = 0; slot < ROW_POOL_SIZE; slot++) {
        if (rowItemIndices[slot] != itemIndex) continue;
        char label[MENU_ITEM_TEXT_CAPACITY];
        char value[MENU_ITEM_TEXT_CAPACITY];
        splitRowText(
            activeItemText[itemIndex],
            label, sizeof(label),
            value, sizeof(value)
        );
        lv_label_set_text(rowLabels[slot], label);
        lv_label_set_text(rowValueLabels[slot], value);
        const bool hasControl =
            inlineDropdownIndexForItem(itemIndex) >= 0 ||
            inlineSliderIndexForItem(itemIndex) >= 0;
        UiTheme::setVisible(
            rowValueLabels[slot], !hasControl && value[0] != '\0');
        UiTheme::setVisible(
            rowChevrons[slot], !hasControl && value[0] == '\0');
        break;
    }
}

bool UiMenuView_openDropdownForItem(int itemIndex) {
    const int index = inlineDropdownIndexForItem(itemIndex);
    if (index < 0 || index >= activeInlineDropdownCount ||
        inlineDropdowns[index] == nullptr) return false;
    focusTouchedItem(itemIndex);
    lv_dropdown_open(inlineDropdowns[index]);
    return true;
}

void UiMenuView_hide() {
    if (container == nullptr) return;
    clearTouchHighlight();
    for (int index = 0; index < INLINE_DROPDOWN_MAX; index++) {
        if (inlineDropdowns[index] != nullptr) {
            lv_dropdown_close(inlineDropdowns[index]);
        }
    }
    activeInlineSliderCount = 0;
    for (int index = 0; index < INLINE_SLIDER_MAX; index++) {
        UiTheme::setVisible(inlineSliders[index], false);
    }
    // A pooled menu must reopen at its beginning.  Otherwise a prior visit
    // to a long list can leave the first item above the viewport.
    if (viewport != nullptr) lv_obj_scroll_to_y(viewport, 0, LV_ANIM_OFF);
    previousTitle[0] = '\0';
    previousSubtitle[0] = '\0';
    previousFooter[0] = '\0';
    previousPosition[0] = '\0';
    previousSelectedIndex = -1;
    firstBoundIndex = -1;
    UiTheme::setVisible(container, false);
}

void UiMenuView_release() {
    if (container != nullptr) lv_obj_delete(container);
    container = nullptr;
    subtitleLabel = nullptr;
    footerLabel = nullptr;
    positionLabel = nullptr;
    viewport = nullptr;
    contentSpacer = nullptr;
    memset(rowCards, 0, sizeof(rowCards));
    memset(rowLabels, 0, sizeof(rowLabels));
    memset(rowValueLabels, 0, sizeof(rowValueLabels));
    memset(rowChevrons, 0, sizeof(rowChevrons));
    memset(inlineDropdowns, 0, sizeof(inlineDropdowns));
    memset(inlineSliders, 0, sizeof(inlineSliders));
    activeInlineDropdownCount = 0;
    activeInlineSliderCount = 0;
    touchActive = false;
}
