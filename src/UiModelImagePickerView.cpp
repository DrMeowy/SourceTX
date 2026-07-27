#include "UiModelImagePickerView.h"

#include <stdint.h>

#include "DisplayConfig.h"
#include "ModelImageCatalog.h"
#include "UiTheme.h"

namespace {

constexpr int COLUMNS = 3;
constexpr int MARGIN = 8;
constexpr int GAP = 6;
constexpr int TOP = 32;
constexpr int CARD_HEIGHT = 80;

lv_obj_t *container = nullptr;
lv_obj_t *subtitleLabel = nullptr;
lv_obj_t *cards[MODEL_IMAGE_COUNT] = {nullptr};
lv_obj_t *images[MODEL_IMAGE_COUNT] = {nullptr};
lv_obj_t *labels[MODEL_IMAGE_COUNT] = {nullptr};
UiModelImagePickerView_ActivateFn activateCallback = nullptr;
UiModelImagePickerView_FocusFn focusCallback = nullptr;
int selectedImage = MODEL_IMAGE_BUGGY;
int pressedImage = -1;

bool releaseInside(lv_event_t *event, int index) {
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr || index < 0 || index >= MODEL_IMAGE_COUNT) return false;
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(cards[index], &area);
    return point.x >= area.x1 && point.x <= area.x2 &&
        point.y >= area.y1 && point.y <= area.y2;
}

void refresh() {
    for (int index = 0; index < MODEL_IMAGE_COUNT; index++) {
        const bool selected = index == selectedImage;
        UiTheme::styleCard(cards[index], selected);
        lv_obj_set_style_text_color(
            labels[index],
            selected ? UiTheme::text() : UiTheme::muted(),
            0
        );
    }
    lv_label_set_text(
        subtitleLabel,
        ModelImageCatalog_name((ModelImageId)selectedImage)
    );
}

void handleCard(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    const int index = (int)(intptr_t)lv_event_get_user_data(event);
    if (code == LV_EVENT_PRESSED) {
        pressedImage = index;
        selectedImage = index;
        refresh();
        if (focusCallback != nullptr) focusCallback(index);
    } else if (code == LV_EVENT_PRESS_LOST) {
        pressedImage = -1;
    } else if (code == LV_EVENT_RELEASED) {
        const bool activate = pressedImage == index && releaseInside(event, index);
        pressedImage = -1;
        if (activate && activateCallback != nullptr) activateCallback(index);
    }
}

}  // namespace

void UiModelImagePickerView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;
    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DISPLAY_WIDTH, UI_CONTENT_HEIGHT);

    subtitleLabel = lv_label_create(container);
    lv_obj_set_style_text_font(subtitleLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(subtitleLabel, UiTheme::success(), 0);
    lv_obj_align(subtitleLabel, LV_ALIGN_TOP_RIGHT, -MARGIN, 9);

    const int cardWidth =
        (DISPLAY_WIDTH - MARGIN * 2 - GAP * (COLUMNS - 1)) / COLUMNS;
    for (int index = 0; index < MODEL_IMAGE_COUNT; index++) {
        const int row = index / COLUMNS;
        const int column = index % COLUMNS;
        cards[index] = UiTheme::createPanel(container, UiTheme::surface());
        lv_obj_set_pos(
            cards[index],
            MARGIN + column * (cardWidth + GAP),
            TOP + row * (CARD_HEIGHT + GAP)
        );
        lv_obj_set_size(cards[index], cardWidth, CARD_HEIGHT);
        UiTheme::styleCard(cards[index], false);
        lv_obj_add_flag(cards[index], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            cards[index],
            handleCard,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)index)
        );

        images[index] = lv_image_create(cards[index]);
        lv_image_set_src(
            images[index],
            ModelImageCatalog_image((ModelImageId)index)
        );
        lv_image_set_scale(images[index], 150);
        // Keep the full-size artwork, but give the label a deliberate gap.
        // Some vehicle silhouettes extend lower than others.
        lv_obj_align(images[index], LV_ALIGN_TOP_MID, 0, -6);

        labels[index] = lv_label_create(cards[index]);
        lv_obj_set_style_text_font(labels[index], UiTheme::bodyFont(), 0);
        lv_obj_set_width(labels[index], cardWidth - 8);
        lv_obj_set_style_text_align(labels[index], LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(labels[index], LV_LABEL_LONG_MODE_DOTS);
        lv_label_set_text(
            labels[index],
            ModelImageCatalog_name((ModelImageId)index)
        );
        lv_obj_align(labels[index], LV_ALIGN_BOTTOM_MID, 0, -3);
    }
    UiModelImagePickerView_hide();
}

void UiModelImagePickerView_setActivateCallback(
    UiModelImagePickerView_ActivateFn callback
) {
    activateCallback = callback;
}

void UiModelImagePickerView_setFocusCallback(
    UiModelImagePickerView_FocusFn callback
) {
    focusCallback = callback;
}

void UiModelImagePickerView_show(ModelImageId selected) {
    selectedImage = ModelImageCatalog_sanitize(selected);
    pressedImage = -1;
    refresh();
    UiTheme::setVisible(container, true);
}

void UiModelImagePickerView_hide() {
    pressedImage = -1;
    UiTheme::setVisible(container, false);
}
