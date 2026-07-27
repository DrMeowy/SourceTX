#include "UiExpoEditorView.h"

#include <stdint.h>

#include "ChannelManager.h"
#include "Config.h"
#include "DisplayConfig.h"
#include "UiTheme.h"
#include "UiValueEditorView.h"

namespace {

constexpr int SAMPLE_COUNT = 17;
constexpr int CHANNEL_ROW_HEIGHT = 30;
constexpr int LEFT_X = 8;
constexpr int LEFT_WIDTH = 136;
constexpr int RIGHT_X = 150;
constexpr int RIGHT_WIDTH = DISPLAY_WIDTH - RIGHT_X - 8;
constexpr int VIEW_HEIGHT = DISPLAY_HEIGHT - UI_CONTENT_Y;

lv_obj_t *container = nullptr;
lv_obj_t *channelViewport = nullptr;
lv_obj_t *channelRows[CRSF_CHANNEL_COUNT] = {nullptr};
lv_obj_t *channelLabels[CRSF_CHANNEL_COUNT] = {nullptr};
lv_obj_t *rateButton = nullptr;
lv_obj_t *rateButtonLabel = nullptr;
lv_obj_t *expoButton = nullptr;
lv_obj_t *expoButtonLabel = nullptr;
lv_obj_t *chart = nullptr;
lv_chart_series_t *referenceSeries = nullptr;
lv_chart_series_t *responseSeries = nullptr;
lv_obj_t *valueLabel = nullptr;
UiExpoEditorView_ActivateFn activateCallback = nullptr;
int selectedChannel = 0;
bool rateSelected = true;

void sendAction(lv_event_t *event) {
    if (activateCallback == nullptr) return;
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_SHORT_CLICKED || code == LV_EVENT_LONG_PRESSED_REPEAT) {
        activateCallback((int)(intptr_t)lv_event_get_user_data(event));
    }
}

lv_obj_t *makeButton(
    lv_obj_t *parent,
    int x,
    int y,
    int width,
    int height,
    const char *text,
    int action
) {
    lv_obj_t *button = UiTheme::createPanel(parent, UiTheme::button());
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, width, height);
    UiTheme::styleButton(button, false, false);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        button,
        sendAction,
        LV_EVENT_ALL,
        reinterpret_cast<void *>((intptr_t)action)
    );
    lv_obj_t *label = lv_label_create(button);
    lv_obj_set_style_text_font(label, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(label, UiTheme::text(), 0);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    return button;
}

void ensureChannelVisible() {
    if (channelViewport == nullptr) return;
    const int top = selectedChannel * CHANNEL_ROW_HEIGHT;
    const int bottom = top + CHANNEL_ROW_HEIGHT;
    const int viewportHeight = lv_obj_get_height(channelViewport);
    int scrollY = lv_obj_get_scroll_y(channelViewport);
    if (scrollY < 0) scrollY = 0;
    if (top < scrollY) {
        lv_obj_scroll_to_y(channelViewport, top, LV_ANIM_OFF);
    } else if (bottom > scrollY + viewportHeight) {
        lv_obj_scroll_to_y(
            channelViewport,
            bottom - viewportHeight,
            LV_ANIM_OFF
        );
    }
}

void refreshChannels() {
    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        const bool selected = channel == selectedChannel;
        lv_obj_set_style_bg_color(
            channelRows[channel],
            selected ? UiTheme::surfaceSelected() : UiTheme::surface(),
            0
        );
        lv_obj_set_style_text_color(
            channelLabels[channel],
            selected ? UiTheme::text() : UiTheme::muted(),
            0
        );
    }
    ensureChannelVisible();
}

void refreshModeButtons() {
    UiTheme::styleButton(rateButton, rateSelected, false);
    UiTheme::styleButton(expoButton, !rateSelected, false);
    lv_obj_set_style_text_color(
        rateButtonLabel,
        rateSelected ? UiTheme::text() : UiTheme::muted(),
        0
    );
    lv_obj_set_style_text_color(
        expoButtonLabel,
        !rateSelected ? UiTheme::text() : UiTheme::muted(),
        0
    );
}

}  // namespace

void UiExpoEditorView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DISPLAY_WIDTH, VIEW_HEIGHT);

    lv_obj_t *channelTitle = lv_label_create(container);
    lv_obj_set_style_text_font(channelTitle, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(channelTitle, UiTheme::muted(), 0);
    lv_obj_set_width(channelTitle, LEFT_WIDTH);
    lv_obj_set_style_text_align(channelTitle, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(channelTitle, "CHANNELS");
    lv_obj_set_pos(channelTitle, LEFT_X, 7);

    channelViewport = UiTheme::createPanel(container, UiTheme::surface());
    lv_obj_set_pos(channelViewport, LEFT_X, 29);
    lv_obj_set_size(channelViewport, LEFT_WIDTH, VIEW_HEIGHT - 37);
    UiTheme::styleCard(channelViewport, false);
    lv_obj_set_style_clip_corner(channelViewport, true, 0);
    lv_obj_add_flag(channelViewport, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(channelViewport, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    lv_obj_clear_flag(channelViewport, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(channelViewport, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(channelViewport, LV_SCROLLBAR_MODE_AUTO);

    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        channelRows[channel] = UiTheme::createPanel(
            channelViewport,
            UiTheme::surface()
        );
        lv_obj_set_pos(channelRows[channel], 1, channel * CHANNEL_ROW_HEIGHT);
        lv_obj_set_size(channelRows[channel], LEFT_WIDTH - 2, CHANNEL_ROW_HEIGHT);
        lv_obj_set_style_radius(channelRows[channel], 0, 0);
        lv_obj_set_style_border_color(channelRows[channel], UiTheme::border(), 0);
        lv_obj_set_style_border_side(
            channelRows[channel], LV_BORDER_SIDE_BOTTOM, 0
        );
        lv_obj_set_style_border_width(
            channelRows[channel],
            channel + 1 < CRSF_CHANNEL_COUNT ? 1 : 0,
            0
        );
        lv_obj_add_flag(channelRows[channel], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            channelRows[channel],
            sendAction,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)channel)
        );

        channelLabels[channel] = lv_label_create(channelRows[channel]);
        lv_obj_set_style_text_font(
            channelLabels[channel], UiTheme::bodyFont(), 0
        );
        lv_label_set_text_fmt(channelLabels[channel], "CH%02d", channel + 1);
        lv_obj_align(channelLabels[channel], LV_ALIGN_LEFT_MID, 12, 0);
    }

    rateButton = makeButton(
        container, RIGHT_X + 64, 3, 92, 29,
        "DR", UI_DR_EXPO_ACTION_RATE
    );
    rateButtonLabel = lv_obj_get_child(rateButton, 0);
    expoButton = makeButton(
        container, RIGHT_X + 166, 3, 92, 29,
        "EXPO", UI_DR_EXPO_ACTION_EXPO
    );
    expoButtonLabel = lv_obj_get_child(expoButton, 0);

    chart = lv_chart_create(container);
    lv_obj_set_pos(chart, RIGHT_X, 38);
    lv_obj_set_size(chart, RIGHT_WIDTH, 187);
    lv_obj_set_style_bg_color(chart, UiTheme::surface(), 0);
    lv_obj_set_style_border_width(chart, 1, 0);
    lv_obj_set_style_border_color(chart, UiTheme::border(), 0);
    lv_obj_set_style_radius(chart, UiTheme::cardRadius(), 0);
    lv_obj_set_style_line_color(chart, UiTheme::track(), LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 1, LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 3, LV_PART_ITEMS);
    lv_obj_set_style_width(chart, 0, LV_PART_INDICATOR);
    lv_obj_set_style_height(chart, 0, LV_PART_INDICATOR);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, SAMPLE_COUNT);
    lv_chart_set_axis_range(chart, LV_CHART_AXIS_PRIMARY_Y, -100, 100);
    lv_chart_set_div_line_count(chart, 5, 5);

    referenceSeries = lv_chart_add_series(
        chart, UiTheme::muted(), LV_CHART_AXIS_PRIMARY_Y
    );
    responseSeries = lv_chart_add_series(
        chart, UiTheme::accent(), LV_CHART_AXIS_PRIMARY_Y
    );
    for (int sample = 0; sample < SAMPLE_COUNT; sample++) {
        const int input = -1000 + sample * 2000 / (SAMPLE_COUNT - 1);
        lv_chart_set_next_value(chart, referenceSeries, input / 10);
        lv_chart_set_next_value(chart, responseSeries, input / 10);
    }

    makeButton(
        container, RIGHT_X + 18, 233, 64, 42,
        "-", UI_VALUE_ACTION_DECREMENT
    );

    lv_obj_t *valueCard = UiTheme::createPanel(container, UiTheme::surface());
    lv_obj_set_pos(valueCard, RIGHT_X + 90, 233);
    lv_obj_set_size(valueCard, 142, 42);
    UiTheme::styleCard(valueCard, false);
    valueLabel = lv_label_create(valueCard);
    lv_obj_set_style_text_font(valueLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(valueLabel, UiTheme::text(), 0);
    lv_obj_center(valueLabel);

    makeButton(
        container, RIGHT_X + 240, 233, 64, 42,
        "+", UI_VALUE_ACTION_INCREMENT
    );

    UiExpoEditorView_hide();
}

void UiExpoEditorView_setActivateCallback(UiExpoEditorView_ActivateFn callback) {
    activateCallback = callback;
}

void UiExpoEditorView_show(
    const ModelConfig &model,
    int channelIndex,
    bool editingRate
) {
    if (container == nullptr || chart == nullptr || responseSeries == nullptr) {
        return;
    }
    selectedChannel = constrain(channelIndex, 0, CRSF_CHANNEL_COUNT - 1);
    rateSelected = editingRate;
    const ChannelConfig &channel = model.channels[selectedChannel];
    int32_t *values = lv_chart_get_series_y_array(chart, responseSeries);
    for (int sample = 0; sample < SAMPLE_COUNT; sample++) {
        const int input = -1000 + sample * 2000 / (SAMPLE_COUNT - 1);
        const int rateOutput = input * channel.rate / 100;
        values[sample] =
            ChannelManager_applyExpo(rateOutput, channel.expo) / 10;
    }
    if (rateSelected) {
        lv_label_set_text_fmt(valueLabel, "DR  %u%%", channel.rate);
    } else {
        lv_label_set_text_fmt(valueLabel, "EXPO  %d%%", channel.expo);
    }
    refreshChannels();
    refreshModeButtons();
    lv_chart_refresh(chart);
    UiTheme::setVisible(container, true);
}

void UiExpoEditorView_hide() {
    UiTheme::setVisible(container, false);
}
