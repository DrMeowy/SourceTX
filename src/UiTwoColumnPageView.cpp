#include "UiTwoColumnPageView.h"

#include <stdio.h>
#include <string.h>

#include "DisplayConfig.h"
#include "UiTheme.h"

namespace {

constexpr size_t TEXT_CAPACITY = 512;
lv_obj_t *container = nullptr;
lv_obj_t *cards[2] = {nullptr, nullptr};
lv_obj_t *titles[2] = {nullptr, nullptr};
lv_obj_t *bodies[2] = {nullptr, nullptr};
char bodyText[2][TEXT_CAPACITY] = {{0}, {0}};

void copyText(char *destination, size_t capacity, const char *source) {
    snprintf(destination, capacity, "%s", source == nullptr ? "" : source);
}

}  // namespace

void UiTwoColumnPageView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;
    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DisplayConfig_width(),
        DisplayConfig_height() - UI_CONTENT_Y);

    constexpr int margin = 8;
    constexpr int gap = 8;
    const int cardWidth =
        (DisplayConfig_width() - margin * 2 - gap) / 2;
    const int cardHeight =
        DisplayConfig_height() - UI_CONTENT_Y - margin * 2;
    for (int column = 0; column < 2; column++) {
        cards[column] = UiTheme::createPanel(container, UiTheme::surface());
        lv_obj_set_pos(cards[column], margin + column * (cardWidth + gap), margin);
        lv_obj_set_size(cards[column], cardWidth, cardHeight);
        UiTheme::styleCard(cards[column], false);
        lv_obj_set_style_pad_all(cards[column], 10, 0);

        titles[column] = lv_label_create(cards[column]);
        lv_obj_set_width(titles[column], cardWidth - 20);
        lv_obj_set_style_text_font(titles[column], UiTheme::titleFont(), 0);
        lv_obj_set_style_text_color(titles[column], UiTheme::accent(), 0);
        lv_obj_align(titles[column], LV_ALIGN_TOP_LEFT, 0, 0);

        bodies[column] = lv_label_create(cards[column]);
        lv_obj_set_width(bodies[column], cardWidth - 20);
        lv_obj_set_height(bodies[column], cardHeight - 42);
        lv_obj_set_style_text_font(bodies[column], &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(bodies[column], UiTheme::text(), 0);
        lv_obj_set_style_text_line_space(bodies[column], 1, 0);
        lv_label_set_long_mode(bodies[column], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_align(bodies[column], LV_ALIGN_TOP_LEFT, 0, 30);
        lv_label_set_text_static(bodies[column], bodyText[column]);
    }
    UiTwoColumnPageView_hide();
}

void UiTwoColumnPageView_show(
    const char *leftTitle,
    const char *leftText,
    const char *rightTitle,
    const char *rightText
) {
    if (container == nullptr) return;
    const char *nextTitles[2] = {
        leftTitle == nullptr ? "" : leftTitle,
        rightTitle == nullptr ? "" : rightTitle
    };
    for (int column = 0; column < 2; column++) {
        if (strcmp(lv_label_get_text(titles[column]), nextTitles[column]) != 0) {
            lv_label_set_text(titles[column], nextTitles[column]);
        }
    }
    const char *nextBodies[2] = {
        leftText == nullptr ? "" : leftText,
        rightText == nullptr ? "" : rightText
    };
    for (int column = 0; column < 2; column++) {
        if (strcmp(bodyText[column], nextBodies[column]) == 0) continue;
        copyText(
            bodyText[column], sizeof(bodyText[column]), nextBodies[column]);
        lv_label_set_text_static(bodies[column], bodyText[column]);
    }
    UiTheme::setVisible(container, true);
}

void UiTwoColumnPageView_hide() {
    UiTheme::setVisible(container, false);
}

bool UiTwoColumnPageView_isVisible() {
    return container != nullptr &&
        !lv_obj_has_flag(container, LV_OBJ_FLAG_HIDDEN);
}

void UiTwoColumnPageView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
    for (int column = 0; column < 2; column++) {
        cards[column] = nullptr;
        titles[column] = nullptr;
        bodies[column] = nullptr;
        bodyText[column][0] = '\0';
    }
}
