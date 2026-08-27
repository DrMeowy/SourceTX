#include "UiCardGridView.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "DisplayConfig.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_20);

static constexpr int CARD_COUNT = 4;

static lv_obj_t *container = nullptr;
static lv_obj_t *cards[CARD_COUNT];
static lv_obj_t *primaryLabels[CARD_COUNT];
static lv_obj_t *secondaryLabels[CARD_COUNT];
static UiCardGridView_ActivateFn activateCallback = nullptr;
static UiCardGridView_FocusFn focusCallback = nullptr;
static int physicalSelectedIndex = 0;
static int touchHighlightedIndex = -1;
static bool touchActive = false;
static int styledHighlightIndex = -2;
static uint8_t styledVisibleMask = 0xFF;
static int styledTheme = -1;
static int styledAccent = -1;

static bool pointInsideCard(const lv_point_t &point, int index) {
    if (
        index < 0 || index >= CARD_COUNT || cards[index] == nullptr ||
        lv_obj_has_flag(cards[index], LV_OBJ_FLAG_HIDDEN)
    ) {
        return false;
    }
    lv_area_t area;
    lv_obj_get_coords(cards[index], &area);
    return
        point.x >= area.x1 && point.x <= area.x2 &&
        point.y >= area.y1 && point.y <= area.y2;
}

static int cardAtPoint(const lv_point_t &point) {
    for (int index = 0; index < CARD_COUNT; index++) {
        if (pointInsideCard(point, index)) return index;
    }
    return -1;
}

static void refreshCardVisuals() {
    const int highlightedIndex = touchActive
        ? touchHighlightedIndex
        : physicalSelectedIndex;
    uint8_t visibleMask = 0;
    for (int index = 0; index < CARD_COUNT; index++) {
        if (cards[index] != nullptr &&
            !lv_obj_has_flag(cards[index], LV_OBJ_FLAG_HIDDEN)) {
            visibleMask |= (uint8_t)(1U << index);
        }
    }
    const int theme = (int)UiTheme::mode();
    const int accent = (int)UiTheme::accentColor();
    if (highlightedIndex == styledHighlightIndex &&
        visibleMask == styledVisibleMask &&
        theme == styledTheme && accent == styledAccent) return;
    styledHighlightIndex = highlightedIndex;
    styledVisibleMask = visibleMask;
    styledTheme = theme;
    styledAccent = accent;

    for (int index = 0; index < CARD_COUNT; index++) {
        if (cards[index] == nullptr || lv_obj_has_flag(cards[index], LV_OBJ_FLAG_HIDDEN)) {
            continue;
        }
        const bool highlighted = index == highlightedIndex;
        UiTheme::styleCard(cards[index], highlighted);
        lv_obj_set_style_text_color(
            primaryLabels[index],
            highlighted ? UiTheme::text() : UiTheme::muted(),
            0
        );
        lv_obj_set_style_text_color(
            secondaryLabels[index],
            highlighted ? UiTheme::accentSoft() : UiTheme::muted(),
            0
        );
    }
}

static void clearTouchHighlight() {
    touchActive = false;
    touchHighlightedIndex = -1;
    refreshCardVisuals();
}

static void focusTouchedCard(int index) {
    if (index < 0 || index >= CARD_COUNT) return;
    const bool changed = index != physicalSelectedIndex;
    physicalSelectedIndex = index;
    touchHighlightedIndex = index;
    if (changed && focusCallback != nullptr) focusCallback(index);
    refreshCardVisuals();
}

static void handleCardInput(lv_event_t *event) {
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

    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        touchActive = true;
        const int index = cardAtPoint(point);
        // Once a finger has focused a card, keep that focus if it slides into the page margin. Release outside
        // still cancels activation, but the interface does not jump back to the old button-navigation item.
        if (index >= 0 && index != touchHighlightedIndex) focusTouchedCard(index);
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        clearTouchHighlight();
        return;
    }

    const int index = touchActive ? cardAtPoint(point) : -1;
    clearTouchHighlight();
    if (index >= 0 && activateCallback != nullptr) activateCallback(index);
}

static void splitLabel(
    const char *source,
    char *primary,
    size_t primarySize,
    char *secondary,
    size_t secondarySize
) {
    if (primary == nullptr || primarySize == 0) return;
    primary[0] = '\0';
    if (secondary == nullptr || secondarySize == 0) return;
    secondary[0] = '\0';
    if (source == nullptr) return;

    const char *lineBreak = strchr(source, '\n');
    if (lineBreak == nullptr) {
        snprintf(primary, primarySize, "%s", source);
        return;
    }

    const size_t primaryLength = (size_t)(lineBreak - source);
    const size_t copyLength = primaryLength < primarySize - 1
        ? primaryLength
        : primarySize - 1;
    memcpy(primary, source, copyLength);
    primary[copyLength] = '\0';
    snprintf(secondary, secondarySize, "%s", lineBreak + 1);
}

void UiCardGridView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    const int viewHeight = DisplayConfig_height() - UI_CONTENT_Y;
    lv_obj_set_size(container, DisplayConfig_width(), viewHeight);

#if DISPLAY_CLASS_SMALL
    const int margin = 5;
    const int gap = 4;
    const int gridTop = 4;
    const int bottomMargin = 5;
#else
    const int margin = 8;
    const int gap = 6;
    const int gridTop = 8;
    const int bottomMargin = 8;
#endif

    const int cardWidth =
        (DisplayConfig_width() - (margin * 2) - gap) / 2;
    const int cardHeight =
        (viewHeight - gridTop - bottomMargin - gap) / 2;

    for (int i = 0; i < CARD_COUNT; i++) {
        const int row = i / 2;
        const int column = i % 2;

        cards[i] = UiTheme::createPanel(container, UiTheme::surface());
        lv_obj_set_pos(
            cards[i],
            margin + column * (cardWidth + gap),
            gridTop + row * (cardHeight + gap)
        );
        lv_obj_set_size(cards[i], cardWidth, cardHeight);
        UiTheme::styleCard(cards[i], false);
        lv_obj_add_flag(cards[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            cards[i],
            handleCardInput,
            LV_EVENT_ALL,
            nullptr
        );

        primaryLabels[i] = lv_label_create(cards[i]);
        lv_obj_set_style_text_font(
            primaryLabels[i],
            UiTheme::titleFont(),
            0
        );
        lv_obj_set_style_text_color(primaryLabels[i], UiTheme::text(), 0);
        lv_obj_set_width(primaryLabels[i], cardWidth - (DISPLAY_CLASS_SMALL ? 10 : 24));
        lv_label_set_long_mode(primaryLabels[i], LV_LABEL_LONG_MODE_DOTS);
#if DISPLAY_CLASS_SMALL
        lv_obj_set_pos(primaryLabels[i], 7, 11);
#else
        lv_obj_align(primaryLabels[i], LV_ALIGN_LEFT_MID, 15, 2);
#endif

        secondaryLabels[i] = lv_label_create(cards[i]);
        lv_obj_set_style_text_font(secondaryLabels[i], UiTheme::bodyFont(), 0);
        lv_obj_set_style_text_color(secondaryLabels[i], UiTheme::muted(), 0);
        lv_obj_set_width(secondaryLabels[i], cardWidth - (DISPLAY_CLASS_SMALL ? 10 : 24));
        lv_label_set_long_mode(secondaryLabels[i], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_align(secondaryLabels[i], LV_ALIGN_BOTTOM_LEFT, DISPLAY_CLASS_SMALL ? 7 : 15, -2);
    }

    UiCardGridView_hide();
}

void UiCardGridView_setActivateCallback(UiCardGridView_ActivateFn callback) {
    activateCallback = callback;
}

void UiCardGridView_setFocusCallback(UiCardGridView_FocusFn callback) {
    focusCallback = callback;
}

void UiCardGridView_show(
    const char *title,
    const char *const items[],
    int itemCount,
    int selectedIndex
) {
    if (container == nullptr) return;
    (void)title;
    if (itemCount < 0) itemCount = 0;
    if (itemCount > CARD_COUNT) itemCount = CARD_COUNT;
    physicalSelectedIndex = selectedIndex;
    touchActive = false;
    touchHighlightedIndex = -1;

    for (int i = 0; i < CARD_COUNT; i++) {
        const bool populated = items != nullptr && i < itemCount;
        UiTheme::setVisible(cards[i], populated);
        if (!populated) continue;

        char primary[24];
        char secondary[24];
        splitLabel(items[i], primary, sizeof(primary), secondary, sizeof(secondary));

        lv_label_set_text(primaryLabels[i], primary);
        lv_label_set_text(secondaryLabels[i], secondary);

    }

    refreshCardVisuals();
    UiTheme::setVisible(container, true);
}

void UiCardGridView_hide() {
    clearTouchHighlight();
    UiTheme::setVisible(container, false);
}

void UiCardGridView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
    for (int index = 0; index < CARD_COUNT; index++) {
        cards[index] = nullptr;
        primaryLabels[index] = nullptr;
        secondaryLabels[index] = nullptr;
    }
    physicalSelectedIndex = 0;
    touchHighlightedIndex = -1;
    touchActive = false;
    styledHighlightIndex = -2;
    styledVisibleMask = 0xFF;
    styledTheme = -1;
    styledAccent = -1;
}
