#include "UiChannelMonitorView.h"

#include <stdio.h>

#include "ChannelValueUtils.h"
#include "Config.h"
#include "DisplayConfig.h"
#include "UiTheme.h"

namespace {

constexpr int CHANNEL_COUNT = CRSF_CHANNEL_COUNT;
constexpr int CHANNELS_PER_COLUMN = 8;
constexpr int COLUMN_COUNT = 2;
constexpr int MARGIN = 8;
constexpr int GAP = 6;
constexpr int VIEW_HEIGHT = DISPLAY_HEIGHT - UI_CONTENT_Y;
constexpr int PANEL_HEIGHT = VIEW_HEIGHT - MARGIN * 2;
constexpr int PANEL_WIDTH =
    (DISPLAY_WIDTH - MARGIN * 2 - GAP) / COLUMN_COUNT;
constexpr int ROW_HEIGHT = PANEL_HEIGHT / CHANNELS_PER_COLUMN;
constexpr int LABEL_WIDTH = 54;
constexpr int VALUE_WIDTH = 38;
constexpr int BAR_X = LABEL_WIDTH + 6;
constexpr int BAR_WIDTH = PANEL_WIDTH - BAR_X - VALUE_WIDTH - 8;

lv_obj_t *container = nullptr;
lv_obj_t *panels[COLUMN_COUNT] = {nullptr};
lv_obj_t *channelLabels[CHANNEL_COUNT] = {nullptr};
lv_obj_t *channelBars[CHANNEL_COUNT] = {nullptr};
lv_obj_t *centerMarks[CHANNEL_COUNT] = {nullptr};
lv_obj_t *valueLabels[CHANNEL_COUNT] = {nullptr};
bool visible = false;

void buildColumn(int column) {
    panels[column] = UiTheme::createPanel(container, UiTheme::surface());
    lv_obj_set_pos(
        panels[column],
        MARGIN + column * (PANEL_WIDTH + GAP),
        MARGIN
    );
    lv_obj_set_size(panels[column], PANEL_WIDTH, PANEL_HEIGHT);
    UiTheme::styleCard(panels[column], false);
    lv_obj_set_style_clip_corner(panels[column], true, 0);

    for (int row = 0; row < CHANNELS_PER_COLUMN; row++) {
        const int channel = column * CHANNELS_PER_COLUMN + row;
        const int rowY = row * ROW_HEIGHT;

        if (row > 0) {
            lv_obj_t *divider = UiTheme::createPanel(
                panels[column],
                UiTheme::border()
            );
            lv_obj_set_pos(divider, 9, rowY);
            lv_obj_set_size(divider, PANEL_WIDTH - 18, 1);
        }

        channelLabels[channel] = lv_label_create(panels[column]);
        lv_obj_set_style_text_font(
            channelLabels[channel], UiTheme::bodyFont(), 0
        );
        lv_obj_set_style_text_color(
            channelLabels[channel], UiTheme::muted(), 0
        );
        lv_obj_set_width(channelLabels[channel], LABEL_WIDTH - 10);
        lv_obj_set_pos(channelLabels[channel], 9, rowY + 9);
        lv_label_set_text_fmt(channelLabels[channel], "CH%02d", channel + 1);

        channelBars[channel] = lv_bar_create(panels[column]);
        lv_obj_set_pos(channelBars[channel], BAR_X, rowY + 10);
        lv_obj_set_size(channelBars[channel], BAR_WIDTH, 13);
        lv_bar_set_range(channelBars[channel], -1000, 1000);
        lv_bar_set_mode(channelBars[channel], LV_BAR_MODE_SYMMETRICAL);
        lv_obj_set_style_bg_color(
            channelBars[channel], UiTheme::track(), LV_PART_MAIN
        );
        lv_obj_set_style_bg_color(
            channelBars[channel], UiTheme::accent(), LV_PART_INDICATOR
        );
        lv_obj_set_style_border_width(channelBars[channel], 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(
            channelBars[channel], UiTheme::border(), LV_PART_MAIN
        );
        lv_obj_set_style_pad_all(channelBars[channel], 1, LV_PART_MAIN);
        lv_obj_set_style_radius(channelBars[channel], 0, LV_PART_MAIN);
        lv_obj_set_style_radius(channelBars[channel], 0, LV_PART_INDICATOR);

        centerMarks[channel] = UiTheme::createPanel(
            panels[column],
            UiTheme::muted()
        );
        lv_obj_set_pos(
            centerMarks[channel],
            BAR_X + BAR_WIDTH / 2,
            rowY + 13
        );
        lv_obj_set_size(centerMarks[channel], 1, 7);

        valueLabels[channel] = lv_label_create(panels[column]);
        lv_obj_set_style_text_font(
            valueLabels[channel], UiTheme::bodyFont(), 0
        );
        lv_obj_set_style_text_color(
            valueLabels[channel], UiTheme::text(), 0
        );
        lv_obj_set_width(valueLabels[channel], VALUE_WIDTH);
        lv_obj_set_style_text_align(
            valueLabels[channel], LV_TEXT_ALIGN_RIGHT, 0
        );
        lv_obj_set_pos(
            valueLabels[channel],
            PANEL_WIDTH - VALUE_WIDTH - 7,
            rowY + 9
        );
        lv_label_set_text(valueLabels[channel], "+0");
    }
}

}  // namespace

void UiChannelMonitorView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DISPLAY_WIDTH, VIEW_HEIGHT);

    for (int column = 0; column < COLUMN_COUNT; column++) {
        buildColumn(column);
    }
    UiChannelMonitorView_hide();
}

void UiChannelMonitorView_show(uint8_t bank) {
    (void)bank;
    if (container == nullptr) return;
    visible = true;
    UiTheme::setVisible(container, true);
}

void UiChannelMonitorView_hide() {
    visible = false;
    UiTheme::setVisible(container, false);
}

bool UiChannelMonitorView_isVisible() {
    return visible;
}

void UiChannelMonitorView_update(
    const ModelConfig &model,
    const uint16_t channels[],
    int channelCount
) {
    (void)model;
    if (!visible || container == nullptr || channels == nullptr) return;

    const int available = channelCount < CHANNEL_COUNT
        ? channelCount
        : CHANNEL_COUNT;
    for (int channel = 0; channel < available; channel++) {
        const int16_t meter = ChannelValueUtils_toSignedMeter(channels[channel]);
        lv_bar_set_value(channelBars[channel], meter, LV_ANIM_OFF);
        lv_label_set_text_fmt(valueLabels[channel], "%+d", (int)(meter / 10));
    }
}
