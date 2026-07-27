#include "UiModelGarageView.h"

#include <stdint.h>

#include "Config.h"
#include "DisplayConfig.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_14);
LV_FONT_DECLARE(lv_font_montserrat_20);

namespace {

constexpr int CARD_COUNT = MODEL_COUNT_MAX;
constexpr int COLUMNS = 2;
constexpr int MARGIN = 8;
constexpr int GAP = 6;
constexpr int TOP = 32;
constexpr int FOOTER_HEIGHT = 20;
constexpr int CARD_HEIGHT = 52;

lv_obj_t *container = nullptr;
lv_obj_t *subtitleLabel = nullptr;
lv_obj_t *footerLabel = nullptr;
lv_obj_t *viewport = nullptr;
lv_obj_t *cards[CARD_COUNT] = {nullptr};
lv_obj_t *labels[CARD_COUNT] = {nullptr};
lv_obj_t *statusLabels[CARD_COUNT] = {nullptr};
UiModelGarageView_ActivateFn activateCallback = nullptr;
UiModelGarageView_FocusFn focusCallback = nullptr;
int selectedModel = 0;
int activeModel = 0;
int touchModel = -1;
bool touchActive = false;
bool touchScrolled = false;
bool pressedWasSelected = false;

constexpr int viewportHeight() {
    return UI_CONTENT_HEIGHT - TOP - FOOTER_HEIGHT;
}

bool pointInside(lv_event_t *event, int index) {
    if (index < 0 || index >= CARD_COUNT || cards[index] == nullptr) return false;
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr) return false;
    lv_point_t point;
    lv_area_t cardArea;
    lv_area_t viewportArea;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(cards[index], &cardArea);
    lv_obj_get_coords(viewport, &viewportArea);
    return point.x >= cardArea.x1 && point.x <= cardArea.x2 &&
        point.y >= cardArea.y1 && point.y <= cardArea.y2 &&
        point.y >= viewportArea.y1 && point.y <= viewportArea.y2;
}

void refreshCards() {
    for (int index = 0; index < CARD_COUNT; index++) {
        if (cards[index] == nullptr) continue;
        const bool highlighted = index == selectedModel;
        UiTheme::styleCard(cards[index], highlighted);
        if (!highlighted && index == activeModel) {
            lv_obj_set_style_border_color(cards[index], UiTheme::success(), 0);
        }
        lv_obj_set_style_text_color(
            labels[index],
            highlighted ? UiTheme::text() : UiTheme::muted(), 0
        );
        lv_obj_set_style_text_color(
            statusLabels[index],
            index == activeModel ? UiTheme::success() : UiTheme::muted(), 0
        );
    }
}

void focusModel(int index) {
    if (index < 0 || index >= CARD_COUNT) return;
    const bool changed = index != selectedModel;
    selectedModel = index;
    touchModel = index;
    refreshCards();
    if (changed && focusCallback != nullptr) focusCallback(index);
}

void handleCardInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (
        code != LV_EVENT_PRESSED &&
        code != LV_EVENT_PRESSING &&
        code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST
    ) return;

    const int index = (int)(intptr_t)lv_event_get_user_data(event);
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr) return;
    if (code == LV_EVENT_PRESSED) {
        touchActive = true;
        touchScrolled = false;
        pressedWasSelected = index == selectedModel;
        focusModel(index);
        return;
    }
    if (code == LV_EVENT_PRESSING) {
        if (lv_indev_get_scroll_obj(indev) != nullptr) touchScrolled = true;
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        touchActive = false;
        touchScrolled = false;
        pressedWasSelected = false;
        touchModel = -1;
        return;
    }

    const bool activate = touchActive && pressedWasSelected && !touchScrolled &&
        touchModel == index && lv_indev_get_scroll_obj(indev) == nullptr &&
        pointInside(event, index);
    touchActive = false;
    touchScrolled = false;
    pressedWasSelected = false;
    touchModel = -1;
    if (activate && activateCallback != nullptr) activateCallback(index);
}

void ensureVisible(int index) {
    if (viewport == nullptr || index < 0) return;
    const int row = index / COLUMNS;
    const int top = row * (CARD_HEIGHT + GAP);
    const int bottom = top + CARD_HEIGHT;
    int scrollY = lv_obj_get_scroll_y(viewport);
    if (scrollY < 0) scrollY = 0;
    if (top < scrollY) lv_obj_scroll_to_y(viewport, top, LV_ANIM_OFF);
    else if (bottom > scrollY + viewportHeight()) {
        lv_obj_scroll_to_y(viewport, bottom - viewportHeight(), LV_ANIM_OFF);
    }
}

}  // namespace

void UiModelGarageView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;
    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DISPLAY_WIDTH, UI_CONTENT_HEIGHT);

    subtitleLabel = lv_label_create(container);
    lv_obj_set_style_text_font(subtitleLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(subtitleLabel, UiTheme::success(), 0);
    lv_obj_align(subtitleLabel, LV_ALIGN_TOP_RIGHT, -MARGIN, 9);

    footerLabel = lv_label_create(container);
    lv_obj_set_style_text_font(footerLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(footerLabel, UiTheme::muted(), 0);
    lv_obj_align(footerLabel, LV_ALIGN_BOTTOM_MID, 0, -1);

    viewport = UiTheme::createPanel(container, UiTheme::background());
    lv_obj_set_style_bg_opa(viewport, LV_OPA_TRANSP, 0);
    lv_obj_set_pos(viewport, MARGIN, TOP);
    lv_obj_set_size(viewport, DISPLAY_WIDTH - MARGIN * 2, viewportHeight());
    lv_obj_add_flag(viewport, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(viewport, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    lv_obj_clear_flag(viewport, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(viewport, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(viewport, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_pad_all(viewport, 0, 0);

    const int cardWidth = (DISPLAY_WIDTH - MARGIN * 2 - GAP) / COLUMNS;
    for (int index = 0; index < CARD_COUNT; index++) {
        const int row = index / COLUMNS;
        const int column = index % COLUMNS;
        cards[index] = UiTheme::createPanel(viewport, UiTheme::surface());
        lv_obj_set_pos(
            cards[index],
            column * (cardWidth + GAP),
            row * (CARD_HEIGHT + GAP)
        );
        lv_obj_set_size(cards[index], cardWidth, CARD_HEIGHT);
        UiTheme::styleCard(cards[index], false);
        lv_obj_add_flag(cards[index], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            cards[index], handleCardInput, LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)index)
        );

        labels[index] = lv_label_create(cards[index]);
        lv_obj_set_style_text_font(labels[index], UiTheme::titleFont(), 0);
        lv_obj_set_width(labels[index], cardWidth - 27);
        lv_label_set_long_mode(labels[index], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_pos(labels[index], 12, 6);

        statusLabels[index] = lv_label_create(cards[index]);
        lv_obj_set_style_text_font(statusLabels[index], &lv_font_montserrat_14, 0);
        lv_obj_set_pos(statusLabels[index], 12, 29);
    }
    UiModelGarageView_hide();
}

void UiModelGarageView_setActivateCallback(UiModelGarageView_ActivateFn callback) {
    activateCallback = callback;
}

void UiModelGarageView_setFocusCallback(UiModelGarageView_FocusFn callback) {
    focusCallback = callback;
}

void UiModelGarageView_show(
    const char *const modelLabels[],
    int modelCount,
    int selectedIndex,
    int activeIndex,
    const char *footer
) {
    if (container == nullptr) return;
    if (modelCount > CARD_COUNT) modelCount = CARD_COUNT;
    selectedModel = constrain(selectedIndex, 0, modelCount > 0 ? modelCount - 1 : 0);
    activeModel = constrain(activeIndex, 0, modelCount > 0 ? modelCount - 1 : 0);
    for (int index = 0; index < CARD_COUNT; index++) {
        const bool populated = index < modelCount && modelLabels != nullptr;
        UiTheme::setVisible(cards[index], populated);
        if (!populated) continue;
        lv_label_set_text(labels[index], modelLabels[index]);
        lv_label_set_text(statusLabels[index], index == activeModel ? "ACTIVE MODEL" : "MODEL SLOT");
    }
    lv_label_set_text_fmt(subtitleLabel, "ACTIVE MODEL %02d", activeModel + 1);
    lv_label_set_text(footerLabel, footer != nullptr ? footer : "");
    refreshCards();
    ensureVisible(selectedModel);
    UiTheme::setVisible(container, true);
}

void UiModelGarageView_hide() {
    touchActive = false;
    touchScrolled = false;
    pressedWasSelected = false;
    touchModel = -1;
    UiTheme::setVisible(container, false);
}
