#include "UiChannelToggleView.h"

#include <stdint.h>

#include "DisplayConfig.h"
#include "UiTheme.h"

namespace {

constexpr int MARGIN = 8;
constexpr int COLUMN_GAP = 6;
constexpr int ROW_GAP = 2;
constexpr int ROW_HEIGHT = 32;
int columnWidth() {
    return (DisplayConfig_width() - MARGIN * 2 - COLUMN_GAP) / 2;
}
constexpr int TRACK_WIDTH = 48;
constexpr int TRACK_HEIGHT = 20;
constexpr int KNOB_SIZE = 16;
int fullContentHeight() { return DisplayConfig_height() - UI_CONTENT_Y; }

lv_obj_t *container = nullptr;
lv_obj_t *rows[CRSF_CHANNEL_COUNT] = {nullptr};
lv_obj_t *labels[CRSF_CHANNEL_COUNT] = {nullptr};
lv_obj_t *tracks[CRSF_CHANNEL_COUNT] = {nullptr};
lv_obj_t *knobs[CRSF_CHANNEL_COUNT] = {nullptr};
bool channelValues[CRSF_CHANNEL_COUNT] = {false};

UiChannelToggleView_ActivateFn activateCallback = nullptr;
UiChannelToggleView_FocusFn focusCallback = nullptr;
int selected = 0;
int pressed = -1;

bool releaseInside(lv_event_t *event, lv_obj_t *object) {
    if (event == nullptr || object == nullptr) return false;
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr) return false;
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(object, &area);
    return point.x >= area.x1 && point.x <= area.x2 &&
        point.y >= area.y1 && point.y <= area.y2;
}

void refresh() {
    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        const bool focused = channel == selected;
        const bool enabled = channelValues[channel];
        lv_obj_set_style_bg_color(
            rows[channel],
            focused ? UiTheme::surfaceSelected() : UiTheme::surface(),
            0
        );
        lv_obj_set_style_text_color(
            labels[channel],
            focused ? UiTheme::text() : UiTheme::muted(),
            0
        );
        lv_obj_set_style_bg_color(
            tracks[channel],
            enabled ? UiTheme::accent() : UiTheme::track(),
            0
        );
        lv_obj_set_x(knobs[channel], enabled ? TRACK_WIDTH - KNOB_SIZE - 2 : 2);
        lv_obj_set_style_bg_color(knobs[channel], UiTheme::text(), 0);
    }
}

void handleRow(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    const int channel = (int)(intptr_t)lv_event_get_user_data(event);
    if (channel < 0 || channel >= CRSF_CHANNEL_COUNT) return;

    if (code == LV_EVENT_PRESSED) {
        pressed = channel;
        if (selected != channel) {
            selected = channel;
            refresh();
            if (focusCallback != nullptr) focusCallback(channel);
        }
    } else if (code == LV_EVENT_PRESS_LOST) {
        pressed = -1;
    } else if (code == LV_EVENT_RELEASED) {
        const bool activate = pressed == channel &&
            releaseInside(event, rows[channel]);
        pressed = -1;
        if (activate && activateCallback != nullptr) activateCallback(channel);
    }
}

}  // namespace

void UiChannelToggleView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    // This screen has no bottom action dock, so use that otherwise-dead 40 px.
    // All eight rows in each column then remain fully visible and touchable.
    lv_obj_set_size(container, DisplayConfig_width(), fullContentHeight());

    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        const int column = channel / 8;
        const int row = channel % 8;
        rows[channel] = UiTheme::createPanel(container, UiTheme::surface());
        lv_obj_set_pos(
            rows[channel],
            MARGIN + column * (columnWidth() + COLUMN_GAP),
            5 + row * (ROW_HEIGHT + ROW_GAP)
        );
        lv_obj_set_size(rows[channel], columnWidth(), ROW_HEIGHT);
        lv_obj_set_style_radius(rows[channel], UiTheme::innerRadius(), 0);
        lv_obj_set_style_border_color(rows[channel], UiTheme::border(), 0);
        lv_obj_set_style_border_side(rows[channel], LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(rows[channel], row < 7 ? 1 : 0, 0);
        lv_obj_add_flag(rows[channel], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            rows[channel],
            handleRow,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)channel)
        );

        labels[channel] = lv_label_create(rows[channel]);
        lv_obj_clear_flag(labels[channel], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_text_font(labels[channel], UiTheme::bodyFont(), 0);
        lv_obj_set_width(labels[channel], columnWidth() - TRACK_WIDTH - 26);
        lv_label_set_long_mode(labels[channel], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_align(labels[channel], LV_ALIGN_LEFT_MID, 10, 0);

        tracks[channel] = UiTheme::createPanel(rows[channel], UiTheme::track());
        // The row owns the interaction. A base LVGL object is clickable by default, so leaving these decorative
        // children clickable made taps on the visible switch miss the row callback.
        lv_obj_clear_flag(tracks[channel], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(tracks[channel], TRACK_WIDTH, TRACK_HEIGHT);
        lv_obj_set_style_radius(tracks[channel], TRACK_HEIGHT / 2, 0);
        lv_obj_align(tracks[channel], LV_ALIGN_RIGHT_MID, -8, 0);

        knobs[channel] = UiTheme::createPanel(tracks[channel], UiTheme::text());
        lv_obj_clear_flag(knobs[channel], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(knobs[channel], KNOB_SIZE, KNOB_SIZE);
        lv_obj_set_style_radius(knobs[channel], KNOB_SIZE / 2, 0);
        lv_obj_set_y(knobs[channel], 2);
    }

    UiChannelToggleView_hide();
}

void UiChannelToggleView_setActivateCallback(
    UiChannelToggleView_ActivateFn callback
) {
    activateCallback = callback;
}

void UiChannelToggleView_setFocusCallback(
    UiChannelToggleView_FocusFn callback
) {
    focusCallback = callback;
}

void UiChannelToggleView_show(
    const char *const rowLabels[],
    const bool values[],
    int selectedChannel
) {
    if (container == nullptr) return;
    selected = constrain(selectedChannel, 0, CRSF_CHANNEL_COUNT - 1);
    pressed = -1;
    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        channelValues[channel] = values != nullptr && values[channel];
        lv_label_set_text(
            labels[channel],
            rowLabels != nullptr && rowLabels[channel] != nullptr
                ? rowLabels[channel]
                : ""
        );
    }
    refresh();
    UiTheme::setVisible(container, true);
}

void UiChannelToggleView_hide() {
    pressed = -1;
    UiTheme::setVisible(container, false);
}

void UiChannelToggleView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        rows[channel] = nullptr;
        labels[channel] = nullptr;
        tracks[channel] = nullptr;
        knobs[channel] = nullptr;
        channelValues[channel] = false;
    }
    selected = 0;
    pressed = -1;
}
