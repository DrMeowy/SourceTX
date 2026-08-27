#include "DashboardClassicWidgetView.h"

#include "DashboardAssets.h"
#include "UiDashboardTheme.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_12);
LV_FONT_DECLARE(lv_font_montserrat_14);

namespace {

constexpr uint32_t COLOR_PANEL = 0x1C1D1F;
constexpr uint32_t COLOR_BORDER = 0x343538;
constexpr uint32_t COLOR_BUTTON = 0x363739;
constexpr uint32_t COLOR_TRACK = 0x3A3B3E;
constexpr uint32_t COLOR_TEXT = 0xF2F3F4;
constexpr uint32_t COLOR_MUTED = 0xA0A2A6;
constexpr uint32_t COLOR_BLUE = 0x4A92F7;
constexpr uint32_t COLOR_GREEN = 0x83B94B;

lv_color_t color(uint32_t value) {
    UiDashboardTheme_configure(UiTheme::mode(), UiTheme::accentColor());
    return UiDashboardTheme_color(value);
}

lv_obj_t *label(
    lv_obj_t *parent, const char *text, const lv_font_t *font,
    uint32_t textColor, int x, int y
) {
    lv_obj_t *object = lv_label_create(parent);
    if (object == nullptr) return nullptr;
    lv_label_set_text(object, text != nullptr ? text : "");
    lv_obj_set_style_text_font(object, font, 0);
    lv_obj_set_style_text_color(object, color(textColor), 0);
    lv_obj_set_pos(object, x, y);
    return object;
}

lv_obj_t *panel(
    lv_obj_t *parent, int x, int y, int width, int height,
    uint32_t fill = COLOR_PANEL
) {
    lv_obj_t *object = lv_obj_create(parent);
    if (object == nullptr) return nullptr;
    lv_obj_remove_style_all(object);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, height);
    lv_obj_set_style_bg_color(object, color(fill), 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(object, 1, 0);
    lv_obj_set_style_border_color(object, color(COLOR_BORDER), 0);
    lv_obj_set_style_radius(object, 7, 0);
    lv_obj_set_style_pad_all(object, 0, 0);
    lv_obj_clear_flag(object, LV_OBJ_FLAG_SCROLLABLE);
    return object;
}

bool base(
    lv_obj_t *parent, int x, int y, int width, int height,
    const char *title, const lv_font_t *titleFont,
    DashboardClassicWidgetObjects &objects
) {
    objects = DashboardClassicWidgetObjects();
    objects.panel = panel(parent, x, y, width, height);
    if (objects.panel == nullptr) return false;
    objects.title = label(objects.panel, title, titleFont, COLOR_TEXT,
        titleFont == &lv_font_montserrat_14 ? 12 : 8,
        titleFont == &lv_font_montserrat_14 ? 8 : 4);
    return objects.title != nullptr;
}

}  // namespace

void DashboardClassicWidget_styleCard(lv_obj_t *object, bool selected) {
    if (object == nullptr) return;
    lv_obj_set_style_bg_color(object,
        color(selected ? 0x263952 : COLOR_PANEL), 0);
    lv_obj_set_style_border_color(object,
        color(selected ? COLOR_BLUE : COLOR_BORDER), 0);
    lv_obj_set_style_border_width(object, selected ? 2 : 1, 0);
    lv_obj_set_style_radius(object, 7, 0);
    lv_obj_set_style_pad_all(object, 0, 0);
}

void DashboardClassicWidget_styleBatteryBar(lv_obj_t *bar) {
    if (bar == nullptr) return;
    lv_bar_set_range(bar, 0, 100);
    lv_obj_set_style_bg_color(bar, color(0x111214), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(bar, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(bar, color(COLOR_MUTED), LV_PART_MAIN);
    lv_obj_set_style_pad_all(bar, 2, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, 1, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, color(COLOR_GREEN), LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar, 0, LV_PART_INDICATOR);
}

void DashboardClassicWidget_stylePositionBar(lv_obj_t *bar) {
    if (bar == nullptr) return;
    lv_bar_set_range(bar, 0, 2000);
    lv_bar_set_value(bar, 1000, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar, color(COLOR_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(bar, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, color(0x7A7D82), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar, 0, LV_PART_INDICATOR);
}

bool DashboardClassicWidget_buildData(
    lv_obj_t *parent, int x, int y, int width, int height,
    const char *titleText, DashboardClassicWidgetObjects &objects
) {
    if (!base(parent, x, y, width, height, titleText,
            &lv_font_montserrat_12, objects)) return false;
    const int textWidth = width > 16 ? width - 16 : width;
    objects.value = label(objects.panel, "--", &lv_font_montserrat_14,
        COLOR_TEXT, 8, height >= 50 ? 19 : 18);
    objects.state = label(objects.panel, "NO DATA", &lv_font_montserrat_10,
        COLOR_MUTED, 8, height >= 50 ? height - 18 : height - 15);
    objects.unit = label(objects.panel, "", &lv_font_montserrat_10,
        COLOR_MUTED, 8, height >= 50 ? height - 18 : height - 15);
    if (objects.value == nullptr || objects.state == nullptr ||
        objects.unit == nullptr) return false;
    for (lv_obj_t *object : {objects.title, objects.value, objects.state}) {
        lv_obj_set_width(object, textWidth);
        lv_label_set_long_mode(object, LV_LABEL_LONG_MODE_DOTS);
    }
    lv_obj_set_width(objects.unit, textWidth);
    lv_obj_set_style_text_align(objects.unit, LV_TEXT_ALIGN_RIGHT, 0);
    return true;
}

bool DashboardClassicWidget_buildModel(
    lv_obj_t *parent, int x, int y, int width, int height,
    DashboardClassicWidgetObjects &objects
) {
    if (!base(parent, x, y, width, height, "MODEL",
            &lv_font_montserrat_14, objects)) return false;
    if (height < 180) {
        objects.value = label(objects.panel, "UNNAMED",
            &lv_font_montserrat_14, COLOR_TEXT, 12, 28);
        objects.state = label(objects.panel, "NO DESCRIPTION",
            &lv_font_montserrat_10, COLOR_MUTED, 12, height - 21);
        if (objects.value == nullptr || objects.state == nullptr) return false;
        lv_obj_set_width(objects.value, width - 24);
        lv_obj_set_width(objects.state, width - 24);
        lv_label_set_long_mode(objects.value, LV_LABEL_LONG_MODE_DOTS);
        lv_label_set_long_mode(objects.state, LV_LABEL_LONG_MODE_DOTS);
        return true;
    }
    objects.image = lv_image_create(objects.panel);
    if (objects.image == nullptr) return false;
    lv_image_set_src(objects.image, &sourceTxDashboardBuggy);
    lv_obj_set_pos(objects.image, 5, 31);
    lv_obj_set_size(objects.image, width > 10 ? width - 10 : width, 82);
    lv_image_set_inner_align(objects.image, LV_IMAGE_ALIGN_CONTAIN);
    objects.value = label(objects.panel, "01: UNNAMED",
        &lv_font_montserrat_14, COLOR_TEXT, 12,
        height > 300 ? 150 : (height >= 200 ? 121 : 67));
    objects.state = label(objects.panel, "NO DESCRIPTION",
        &lv_font_montserrat_10, COLOR_MUTED, 12,
        height > 300 ? 176 : (height >= 200 ? 145 : 91));
    if (objects.value == nullptr || objects.state == nullptr) return false;
    lv_obj_set_width(objects.value, width - 24);
    lv_obj_set_width(objects.state, width - 24);
    lv_obj_set_height(objects.value, 20);
    lv_label_set_long_mode(objects.value, LV_LABEL_LONG_MODE_DOTS);
    if (width <= 120) {
        lv_obj_set_height(objects.state, 15);
        lv_label_set_long_mode(objects.state, LV_LABEL_LONG_MODE_DOTS);
    } else {
        lv_label_set_long_mode(objects.state, LV_LABEL_LONG_MODE_WRAP);
    }
    objects.button = panel(objects.panel, 12,
        height - (height > 300 ? 43 : 41), width - 24, 28,
        COLOR_BUTTON);
    if (objects.button == nullptr) return false;
    lv_obj_set_style_border_width(objects.button, 0, 0);
    lv_obj_set_style_radius(objects.button, 3, 0);
    objects.labels[0] = label(objects.button,
        width < 108 ? "MODEL" : "MODEL SELECT",
        &lv_font_montserrat_10, COLOR_TEXT, 0, 0);
    if (objects.labels[0] == nullptr) return false;
    lv_obj_center(objects.labels[0]);
    return true;
}

bool DashboardClassicWidget_buildBattery(
    lv_obj_t *parent, int x, int y, int width, int height,
    DashboardClassicWidgetObjects &objects
) {
    if (!base(parent, x, y, width, height, "BATTERY",
            &lv_font_montserrat_12, objects)) return false;
    lv_obj_set_pos(objects.title, 9, 6);
    objects.labels[0] = label(objects.panel, "TX", &lv_font_montserrat_10,
        COLOR_MUTED, 9, 25);
    objects.value = label(objects.panel, "--.-V", &lv_font_montserrat_14,
        COLOR_TEXT, 25, 22);
    objects.labels[1] = label(objects.panel, "RX", &lv_font_montserrat_10,
        COLOR_MUTED, 9, 65);
    objects.labels[2] = label(objects.panel, "--.-V", &lv_font_montserrat_14,
        COLOR_TEXT, 25, 62);
    if (objects.labels[0] == nullptr || objects.value == nullptr ||
        objects.labels[1] == nullptr || objects.labels[2] == nullptr) return false;
    for (uint8_t index = 0; index < 2; index++) {
        objects.bars[index] = lv_bar_create(objects.panel);
        if (objects.bars[index] == nullptr) return false;
        lv_obj_set_pos(objects.bars[index], 9, index == 0 ? 43 : 83);
        lv_obj_set_size(objects.bars[index], width - 18, 12);
        DashboardClassicWidget_styleBatteryBar(objects.bars[index]);
    }
    return true;
}

bool DashboardClassicWidget_buildSignal(
    lv_obj_t *parent, int x, int y, int width, int height,
    DashboardClassicWidgetObjects &objects
) {
    if (!base(parent, x, y, width, height, "SIGNAL",
            &lv_font_montserrat_12, objects)) return false;
    lv_obj_set_pos(objects.title, 9, 6);
    objects.value = label(objects.panel, "RSSI --", &lv_font_montserrat_14,
        COLOR_TEXT, 9, 27);
    objects.labels[0] = label(objects.panel, "LQ --%", &lv_font_montserrat_10,
        COLOR_MUTED, 9, 49);
    if (objects.value == nullptr || objects.labels[0] == nullptr) return false;
    for (uint8_t index = 0; index < 5; index++) {
        objects.bars[index] = lv_obj_create(objects.panel);
        if (objects.bars[index] == nullptr) return false;
        lv_obj_remove_style_all(objects.bars[index]);
        lv_obj_set_pos(objects.bars[index], 10 + index * 11, 98 - index * 5);
        lv_obj_set_size(objects.bars[index], 8, 7 + index * 5);
        lv_obj_set_style_bg_color(objects.bars[index], color(COLOR_TRACK), 0);
        lv_obj_set_style_bg_opa(objects.bars[index], LV_OPA_COVER, 0);
    }
    return true;
}

bool DashboardClassicWidget_buildRf(
    lv_obj_t *parent, int x, int y, int width, int height,
    DashboardClassicWidgetObjects &objects
) {
    if (!base(parent, x, y, width, height, "TX",
            &lv_font_montserrat_12, objects)) return false;
    lv_obj_set_pos(objects.title, 9, 6);
    objects.labels[0] = label(objects.panel, "PACKET", &lv_font_montserrat_10,
        COLOR_MUTED, 9, 25);
    objects.value = label(objects.panel, "--", &lv_font_montserrat_14,
        COLOR_TEXT, 9, 38);
    objects.labels[1] = label(objects.panel, "POWER", &lv_font_montserrat_10,
        COLOR_MUTED, 9, 61);
    objects.labels[2] = label(objects.panel, "--mW", &lv_font_montserrat_14,
        COLOR_TEXT, 9, 74);
    if (objects.labels[0] == nullptr || objects.value == nullptr ||
        objects.labels[1] == nullptr || objects.labels[2] == nullptr) return false;
    lv_obj_set_width(objects.value, width - 18);
    lv_label_set_long_mode(objects.value, LV_LABEL_LONG_MODE_DOTS);
    objects.button = panel(objects.panel, 9, height - 23, width - 18, 17,
        COLOR_BUTTON);
    if (objects.button == nullptr) return false;
    lv_obj_set_style_border_width(objects.button, 0, 0);
    lv_obj_set_style_radius(objects.button, 3, 0);
    objects.labels[3] = label(objects.button, "TELEM", &lv_font_montserrat_10,
        COLOR_TEXT, 0, 0);
    if (objects.labels[3] == nullptr) return false;
    lv_obj_center(objects.labels[3]);
    return true;
}

bool DashboardClassicWidget_buildChannels(
    lv_obj_t *parent, int x, int y, int width, int height,
    uint8_t channelCount, DashboardClassicWidgetObjects &objects
) {
    if (channelCount < 1) channelCount = 1;
    if (channelCount > DASHBOARD_CLASSIC_MAX_CHANNELS) {
        channelCount = DASHBOARD_CLASSIC_MAX_CHANNELS;
    }
    if (!base(parent, x, y, width, height, "CHANNEL MONITOR",
            &lv_font_montserrat_10, objects)) return false;
    lv_obj_set_pos(objects.title, 9, 6);
    const int sidePadding = 0;
    const int columnWidth = (width - sidePadding * 2) / channelCount;
    const int gridWidth = columnWidth * channelCount;
    const int startX = (width - gridWidth) / 2;
    int barWidth = columnWidth - 12;
    const int maximumBarWidth = 13;
    if (barWidth > maximumBarWidth) barWidth = maximumBarWidth;
    if (barWidth < 7) barWidth = 7;
    int barHeight = height - 46;
    if (barHeight < 10) barHeight = 10;
    for (uint8_t channel = 0; channel < channelCount; channel++) {
        const int columnX = startX + channel * columnWidth;
        const int barX = columnX + (columnWidth - barWidth) / 2;
        objects.channelLabels[channel] = label(objects.panel, "",
            &lv_font_montserrat_10, COLOR_MUTED, columnX, 22);
        objects.bars[channel] = lv_bar_create(objects.panel);
        if (objects.channelLabels[channel] == nullptr ||
            objects.bars[channel] == nullptr) return false;
        lv_obj_set_width(objects.channelLabels[channel], columnWidth);
        lv_obj_set_style_text_align(objects.channelLabels[channel],
            LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text_fmt(objects.channelLabels[channel], "%u", channel + 1U);
        lv_obj_set_pos(objects.bars[channel], barX, 38);
        lv_obj_set_size(objects.bars[channel], barWidth, barHeight);
        DashboardClassicWidget_stylePositionBar(objects.bars[channel]);
    }
    return true;
}
