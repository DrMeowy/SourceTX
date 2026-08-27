#include "UiDashboardLayout.h"

#include <stdio.h>
#include <string.h>

#include "DashboardClassicWidgetView.h"
#include "DisplayConfig.h"
#include "UiGlobalActions.h"
#include "UiDashboardTheme.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_12);
LV_FONT_DECLARE(lv_font_montserrat_14);

namespace {

constexpr uint32_t COLOR_HEADER = 0x000000;
constexpr uint32_t COLOR_BACKGROUND_TOP = 0x131416;
constexpr uint32_t COLOR_BACKGROUND_BOTTOM = 0x101113;
constexpr uint32_t COLOR_PANEL = 0x1C1D1F;
constexpr uint32_t COLOR_PANEL_BORDER = 0x343538;
constexpr uint32_t COLOR_TRACK = 0x3A3B3E;
constexpr uint32_t COLOR_TEXT = 0xF2F3F4;
constexpr uint32_t COLOR_MUTED = 0xA0A2A6;
constexpr uint32_t COLOR_BLUE = 0x4A92F7;
constexpr uint32_t COLOR_GREEN = 0x83B94B;

constexpr int PORTRAIT_OUTER_MARGIN = 8;
constexpr int PORTRAIT_CARD_GAP = 6;
constexpr int PORTRAIT_MODEL_WIDTH = 138;
constexpr int PORTRAIT_UPPER_HEIGHT = 270;
constexpr int PORTRAIT_INSTRUMENTS_X =
    PORTRAIT_OUTER_MARGIN + PORTRAIT_MODEL_WIDTH + PORTRAIT_CARD_GAP;
constexpr int PORTRAIT_INSTRUMENTS_WIDTH =
    320 - PORTRAIT_INSTRUMENTS_X - PORTRAIT_OUTER_MARGIN;
constexpr int PORTRAIT_INSTRUMENT_LEFT_WIDTH =
    (PORTRAIT_INSTRUMENTS_WIDTH - PORTRAIT_CARD_GAP) / 2;
constexpr int PORTRAIT_INSTRUMENT_RIGHT_WIDTH =
    PORTRAIT_INSTRUMENTS_WIDTH - PORTRAIT_CARD_GAP -
    PORTRAIT_INSTRUMENT_LEFT_WIDTH;
constexpr int PORTRAIT_INSTRUMENT_ROW_HEIGHT = 132;
constexpr int PORTRAIT_LOWER_ROW_Y =
    PORTRAIT_INSTRUMENT_ROW_HEIGHT + PORTRAIT_CARD_GAP;
constexpr int PORTRAIT_TIMER_HEIGHT = 63;
constexpr int PORTRAIT_CHANNEL_Y =
    4 + PORTRAIT_UPPER_HEIGHT + PORTRAIT_CARD_GAP;
constexpr int PORTRAIT_CHANNEL_HEIGHT = 112;

inline lv_color_t color(uint32_t hex) {
    return UiDashboardTheme_color(hex);
}

lv_obj_t *makeLabel(
    lv_obj_t *parent,
    const char *text,
    const lv_font_t *font,
    uint32_t textColor,
    int x,
    int y
) {
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, color(textColor), 0);
    lv_obj_set_pos(label, x, y);
    return label;
}

lv_obj_t *makePanel(
    lv_obj_t *parent,
    int x,
    int y,
    int width,
    int height,
    uint32_t fill = COLOR_PANEL
) {
    lv_obj_t *panel = lv_obj_create(parent);
    lv_obj_remove_style_all(panel);
    lv_obj_set_pos(panel, x, y);
    lv_obj_set_size(panel, width, height);
    lv_obj_set_style_bg_color(panel, color(fill), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(panel, 1, 0);
    lv_obj_set_style_border_color(panel, color(COLOR_PANEL_BORDER), 0);
    lv_obj_set_style_radius(panel, 7, 0);
    lv_obj_set_style_pad_all(panel, 0, 0);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    return panel;
}

void makeClickable(lv_obj_t *object, int action, lv_event_cb_t handler) {
    lv_obj_add_flag(object, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        object,
        handler,
        LV_EVENT_ALL,
        reinterpret_cast<void *>((intptr_t)action)
    );
}

void buildHeader(
    UiDashboardLayoutObjects &ui,
    lv_event_cb_t actionHandler
) {
    const bool portrait = DisplayConfig_isPortrait();
    lv_obj_t *header = makePanel(
        ui.root,
        0,
        0,
        DisplayConfig_width(),
        36,
        COLOR_HEADER
    );
    lv_obj_set_style_radius(header, 0, 0);
    lv_obj_set_style_border_width(header, 0, 0);

    makeLabel(header, portrait ? "TX BATT" : "TX BATTERY",
        &lv_font_montserrat_10, COLOR_MUTED, portrait ? 8 : 12, 3);
    ui.headerBatteryLabel = makeLabel(
        header,
        "--.-V",
        &lv_font_montserrat_14,
        COLOR_TEXT,
        portrait ? 8 : 12,
        15
    );
    makeLabel(header, "MODEL", &lv_font_montserrat_10, COLOR_MUTED,
        portrait ? 76 : 104, 3);
    ui.headerModelLabel = makeLabel(
        header,
        "01: UNNAMED",
        &lv_font_montserrat_14,
        COLOR_TEXT,
        portrait ? 76 : 104,
        15
    );
    lv_obj_set_width(ui.headerModelLabel, portrait ? 116 : 205);
    lv_label_set_long_mode(ui.headerModelLabel, LV_LABEL_LONG_MODE_DOTS);

    // The icon remains centered in the same visual position, while its touch
    // target is wider than the clock target beside it.
    ui.settingsButton = makePanel(header, portrait ? 194 : 302, 0,
        portrait ? 42 : 64, 36, COLOR_HEADER);
    lv_obj_set_style_border_width(ui.settingsButton, 0, 0);
    lv_obj_t *settingsIcon = makeLabel(
        ui.settingsButton,
        LV_SYMBOL_SETTINGS,
        &lv_font_montserrat_14,
        COLOR_MUTED,
        0,
        0
    );
    lv_obj_center(settingsIcon);
    makeClickable(
        ui.settingsButton,
        UI_GLOBAL_ACTION_DASHBOARD_SETTINGS,
        actionHandler
    );

    ui.timeLabel = makeLabel(
        header,
        "--:-- --",
        &lv_font_montserrat_14,
        COLOR_TEXT,
        portrait ? 238 : 358,
        3
    );
    lv_obj_set_width(ui.timeLabel, portrait ? 74 : 110);
    lv_obj_set_style_text_align(ui.timeLabel, LV_TEXT_ALIGN_RIGHT, 0);
    ui.dateLabel = makeLabel(
        header,
        "--- --, ----",
        &lv_font_montserrat_10,
        COLOR_MUTED,
        portrait ? 238 : 358,
        19
    );
    lv_obj_set_width(ui.dateLabel, portrait ? 74 : 110);
    lv_obj_set_style_text_align(ui.dateLabel, LV_TEXT_ALIGN_RIGHT, 0);

    ui.clockButton = lv_obj_create(header);
    lv_obj_remove_style_all(ui.clockButton);
    // Only the visible time/date region should open clock settings. Keeping a
    // clear gap from the gear prevents edge presses selecting the clock.
    lv_obj_set_pos(ui.clockButton, portrait ? 238 : 374, 0);
    lv_obj_set_size(ui.clockButton, portrait ? 82 : 102, 36);
    lv_obj_set_style_bg_opa(ui.clockButton, LV_OPA_TRANSP, 0);
    makeClickable(
        ui.clockButton,
        UI_GLOBAL_ACTION_DASHBOARD_CLOCK,
        actionHandler
    );
}

void buildModelCard(
    UiDashboardLayoutObjects &ui,
    lv_event_cb_t actionHandler
) {
    const bool portrait = DisplayConfig_isPortrait();
    DashboardClassicWidgetObjects widget;
    DashboardClassicWidget_buildModel(ui.mainContent, PORTRAIT_OUTER_MARGIN, 4,
        portrait ? PORTRAIT_MODEL_WIDTH : 138,
        portrait ? PORTRAIT_UPPER_HEIGHT : 228, widget);
    ui.modelCard = widget.panel;
    ui.modelImage = widget.image;
    ui.modelLabel = widget.value;
    ui.vehicleDescriptionLabel = widget.state;
    if (portrait) {
        lv_obj_set_height(ui.modelImage, 94);
        lv_image_set_inner_align(ui.modelImage, LV_IMAGE_ALIGN_CONTAIN);
        lv_obj_set_y(ui.modelLabel, 137);
        lv_obj_set_y(ui.vehicleDescriptionLabel, 163);
    }
    makeClickable(
        ui.modelCard,
        UI_GLOBAL_ACTION_DASHBOARD_MODEL,
        actionHandler
    );
    makeClickable(widget.button, UI_GLOBAL_ACTION_DASHBOARD_MODEL, actionHandler);
}

void buildBatteryCard(
    lv_obj_t *parent,
    UiDashboardLayoutObjects &ui,
    lv_event_cb_t actionHandler
) {
    const bool portrait = DisplayConfig_isPortrait();
    DashboardClassicWidgetObjects widget;
    DashboardClassicWidget_buildBattery(parent, 0, 0,
        portrait ? PORTRAIT_INSTRUMENT_LEFT_WIDTH : 76,
        portrait ? PORTRAIT_INSTRUMENT_ROW_HEIGHT : 119, widget);
    ui.batteryCard = widget.panel;
    ui.txVoltageLabel = widget.value;
    ui.rxVoltageLabel = widget.labels[2];
    ui.txBatteryBar = widget.bars[0];
    ui.rxBatteryBar = widget.bars[1];
    makeClickable(
        ui.batteryCard,
        UI_GLOBAL_ACTION_DASHBOARD_BATTERY,
        actionHandler
    );
}

void buildSignalCard(lv_obj_t *parent, UiDashboardLayoutObjects &ui) {
    const bool portrait = DisplayConfig_isPortrait();
    DashboardClassicWidgetObjects widget;
    DashboardClassicWidget_buildSignal(parent,
        portrait ? PORTRAIT_INSTRUMENT_LEFT_WIDTH + PORTRAIT_CARD_GAP : 81,
        0,
        portrait ? PORTRAIT_INSTRUMENT_RIGHT_WIDTH : 76,
        portrait ? PORTRAIT_INSTRUMENT_ROW_HEIGHT : 119, widget);
    ui.rssiLabel = widget.value;
    ui.lqLabel = widget.labels[0];
    for (int index = 0; index < 5; index++) {
        ui.signalBars[index] = widget.bars[index];
    }
}

void buildTxCard(
    lv_obj_t *parent,
    UiDashboardLayoutObjects &ui,
    lv_event_cb_t actionHandler
) {
    const bool portrait = DisplayConfig_isPortrait();
    DashboardClassicWidgetObjects widget;
    DashboardClassicWidget_buildRf(parent, portrait ? 0 : 162,
        portrait ? PORTRAIT_LOWER_ROW_Y : 0,
        portrait ? PORTRAIT_INSTRUMENT_LEFT_WIDTH : 76,
        portrait ? PORTRAIT_INSTRUMENT_ROW_HEIGHT : 119, widget);
    ui.txCard = widget.panel;
    ui.packetRateLabel = widget.value;
    ui.txPowerLabel = widget.labels[2];
    makeClickable(ui.txCard, UI_GLOBAL_ACTION_DASHBOARD_TX, actionHandler);
    makeClickable(widget.button, UI_GLOBAL_ACTION_DASHBOARD_TX, actionHandler);
}

void buildTimerCards(
    lv_obj_t *parent,
    UiDashboardLayoutObjects &ui,
    lv_event_cb_t actionHandler
) {
    const bool portrait = DisplayConfig_isPortrait();
    for (uint8_t index = 0; index < 2; index++) {
        DashboardClassicWidgetObjects widget;
        DashboardClassicWidget_buildData(parent,
            portrait ? PORTRAIT_INSTRUMENT_LEFT_WIDTH + PORTRAIT_CARD_GAP : 243,
            portrait ? (index == 0
                ? PORTRAIT_LOWER_ROW_Y
                : PORTRAIT_LOWER_ROW_Y + PORTRAIT_TIMER_HEIGHT +
                    PORTRAIT_CARD_GAP)
                : (index == 0 ? 0 : 62),
            portrait ? PORTRAIT_INSTRUMENT_RIGHT_WIDTH : 77,
            portrait ? PORTRAIT_TIMER_HEIGHT : 57,
            index == 0 ? "TIMER 1" : "TIMER 2", widget);
        ui.timerCards[index] = widget.panel;
        ui.dataTitleLabels[index] = widget.title;
        ui.dataValueLabels[index] = widget.value;
        ui.dataStateLabels[index] = widget.state;
        lv_obj_add_flag(widget.unit, LV_OBJ_FLAG_HIDDEN);

        ui.dataTouchAreas[index] = lv_obj_create(ui.timerCards[index]);
        lv_obj_remove_style_all(ui.dataTouchAreas[index]);
        lv_obj_set_pos(ui.dataTouchAreas[index], 0, 0);
        lv_obj_set_size(ui.dataTouchAreas[index],
            portrait ? PORTRAIT_INSTRUMENT_RIGHT_WIDTH : 77,
            portrait ? PORTRAIT_TIMER_HEIGHT : 57);
        lv_obj_set_style_bg_opa(ui.dataTouchAreas[index], LV_OPA_TRANSP, 0);
        makeClickable(
            ui.dataTouchAreas[index],
            index == 0
                ? UI_GLOBAL_ACTION_DASHBOARD_CARD_1
                : UI_GLOBAL_ACTION_DASHBOARD_CARD_2,
            actionHandler
        );
    }
}

void buildChannelMonitor(
    lv_obj_t *parent,
    UiDashboardLayoutObjects &ui,
    lv_event_cb_t swipeHandler
) {
    const bool portrait = DisplayConfig_isPortrait();
    const int cardX = portrait ? PORTRAIT_OUTER_MARGIN : 0;
    const int cardY = portrait ? PORTRAIT_CHANNEL_Y : 124;
    const int cardWidth = portrait
        ? 320 - PORTRAIT_OUTER_MARGIN * 2 : 320;
    const int cardHeight = portrait ? PORTRAIT_CHANNEL_HEIGHT : 104;
    DashboardClassicWidgetObjects widget;
    DashboardClassicWidget_buildChannels(parent, cardX, cardY,
        cardWidth, cardHeight, UI_DASHBOARD_CHANNEL_COUNT, widget);
    lv_obj_t *card = widget.panel;
    ui.channelMonitorCard = widget.panel;
    for (int channel = 0; channel < UI_DASHBOARD_CHANNEL_COUNT; channel++) {
        ui.channelBars[channel] = widget.bars[channel];
    }

    lv_obj_t *swipeCapture = lv_obj_create(card);
    lv_obj_remove_style_all(swipeCapture);
    lv_obj_set_pos(swipeCapture, 0, 0);
    lv_obj_set_size(swipeCapture, cardWidth, cardHeight);
    lv_obj_set_style_bg_opa(swipeCapture, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(swipeCapture, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(swipeCapture, swipeHandler, LV_EVENT_ALL, nullptr);
}

void buildQuickBar(
    UiDashboardLayoutObjects &ui,
    lv_event_cb_t actionHandler
) {
    const bool portrait = DisplayConfig_isPortrait();
    const int dockY = DisplayConfig_dockY();
    const int segmentWidth = DisplayConfig_width() / 4;
    const int portraitMargin = 8;
    const int portraitGap = 5;
    const int portraitButtonWidth =
        (DisplayConfig_width() - portraitMargin * 2 - portraitGap * 3) / 4;
    static const char *const LABELS[4] = {
        "+ TRIM/SUB-TRIM",
        LV_SYMBOL_EYE_OPEN " SERVO VIEW",
        LV_SYMBOL_REFRESH " DR / EXPO",
        LV_SYMBOL_LIST " MIXERS"
    };
    static const int ACTIONS[4] = {
        UI_GLOBAL_ACTION_DASHBOARD_QUICK_1,
        UI_GLOBAL_ACTION_DASHBOARD_QUICK_2,
        UI_GLOBAL_ACTION_DASHBOARD_QUICK_3,
        UI_GLOBAL_ACTION_DASHBOARD_QUICK_4
    };
    for (int index = 0; index < 4; index++) {
        ui.quickButtons[index] = makePanel(
            ui.root,
            portrait
                ? portraitMargin + index *
                    (portraitButtonWidth + portraitGap)
                : 8 + index * 117,
            portrait ? dockY - 4 : 276,
            portrait ? portraitButtonWidth : 112,
            portrait ? 38 : 38
        );
        makeClickable(ui.quickButtons[index], ACTIONS[index], actionHandler);
        ui.quickLabels[index] = makeLabel(
            ui.quickButtons[index],
            LABELS[index],
            &lv_font_montserrat_12,
            COLOR_TEXT,
            0,
            0
        );
        lv_obj_set_width(ui.quickLabels[index],
            portrait ? portraitButtonWidth - 8 : 104);
        lv_label_set_long_mode(ui.quickLabels[index], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(
            ui.quickLabels[index],
            LV_TEXT_ALIGN_CENTER,
            0
        );
        lv_obj_center(ui.quickLabels[index]);
    }

    // Keep the inset card geometry, but divide the complete lower touch band between the four actions. This
    // removes dead gaps and reaches the panel's physical bottom edge without visually enlarging the buttons.
    static const int TOUCH_X[4] = {0, 123, 240, 357};
    static const int TOUCH_WIDTH[4] = {123, 117, 117, 123};
    for (int index = 0; index < 4; index++) {
        ui.quickTouchAreas[index] = lv_obj_create(ui.root);
        lv_obj_remove_style_all(ui.quickTouchAreas[index]);
        lv_obj_set_pos(ui.quickTouchAreas[index],
            portrait ? index * segmentWidth : TOUCH_X[index],
            portrait ? dockY : 270);
        lv_obj_set_size(
            ui.quickTouchAreas[index],
            portrait ? (index == 3
                ? DisplayConfig_width() - index * segmentWidth
                : segmentWidth) : TOUCH_WIDTH[index],
            portrait ? UI_DOCK_HEIGHT : DisplayConfig_height() - 270
        );
        lv_obj_set_style_bg_opa(
            ui.quickTouchAreas[index],
            LV_OPA_TRANSP,
            0
        );
        makeClickable(
            ui.quickTouchAreas[index],
            ACTIONS[index],
            actionHandler
        );
    }
}

lv_obj_t *focusObject(
    UiDashboardLayoutObjects &ui,
    DashboardFocus focus
) {
    switch (focus) {
        case DASH_FOCUS_MODEL: return ui.modelCard;
        case DASH_FOCUS_BATTERY: return ui.batteryCard;
        case DASH_FOCUS_TX: return ui.txCard;
        case DASH_FOCUS_TIMER: return ui.timerCards[0];
        case DASH_FOCUS_TRIM: return ui.quickButtons[0];
        case DASH_FOCUS_SERVO: return ui.quickButtons[1];
        case DASH_FOCUS_EXPO: return ui.quickButtons[2];
        case DASH_FOCUS_MIXERS: return ui.quickButtons[3];
        case DASH_FOCUS_SETTINGS: return ui.settingsButton;
        case DASH_FOCUS_CHANNEL_MONITOR: return ui.channelMonitorCard;
        default: return nullptr;
    }
}

void resetFocusObject(
    UiDashboardLayoutObjects &ui,
    lv_obj_t *object
) {
    if (object == nullptr) return;
    const bool headerControl = object == ui.settingsButton;
    lv_obj_set_style_bg_color(
        object,
        color(headerControl ? COLOR_HEADER : COLOR_PANEL),
        0
    );
    lv_obj_set_style_border_color(object, color(COLOR_PANEL_BORDER), 0);
    lv_obj_set_style_border_width(object, headerControl ? 0 : 1, 0);
}

}  // namespace

void UiDashboardLayout_build(
    lv_obj_t *parent,
    UiDashboardLayoutObjects &ui,
    lv_event_cb_t actionHandler,
    lv_event_cb_t channelSwipeHandler
) {
    UiDashboardTheme_configure(UiTheme::mode(), UiTheme::accentColor());
    ui.root = lv_obj_create(parent);
    lv_obj_remove_style_all(ui.root);
    lv_obj_set_pos(ui.root, 0, 0);
    lv_obj_set_size(ui.root, DisplayConfig_width(), DisplayConfig_height());
    lv_obj_set_style_bg_color(ui.root, color(COLOR_BACKGROUND_TOP), 0);
    lv_obj_set_style_bg_grad_color(
        ui.root,
        color(COLOR_BACKGROUND_BOTTOM),
        0
    );
    lv_obj_set_style_bg_grad_dir(ui.root, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(ui.root, LV_OPA_COVER, 0);
    lv_obj_clear_flag(ui.root, LV_OBJ_FLAG_SCROLLABLE);

    buildHeader(ui, actionHandler);
    ui.mainContent = lv_obj_create(ui.root);
    lv_obj_remove_style_all(ui.mainContent);
    lv_obj_set_pos(ui.mainContent, 0, 38);
    lv_obj_set_size(ui.mainContent, DisplayConfig_width(),
        DisplayConfig_isPortrait()
            ? DisplayConfig_contentHeight() - 2 : 234);
    lv_obj_clear_flag(ui.mainContent, LV_OBJ_FLAG_SCROLLABLE);
    buildModelCard(ui, actionHandler);

    lv_obj_t *instruments = lv_obj_create(ui.mainContent);
    lv_obj_remove_style_all(instruments);
    lv_obj_set_pos(instruments,
        DisplayConfig_isPortrait() ? PORTRAIT_INSTRUMENTS_X : 152, 4);
    lv_obj_set_size(instruments,
        DisplayConfig_isPortrait() ? PORTRAIT_INSTRUMENTS_WIDTH : 320,
        DisplayConfig_isPortrait() ? PORTRAIT_UPPER_HEIGHT : 228);
    lv_obj_clear_flag(instruments, LV_OBJ_FLAG_SCROLLABLE);
    buildBatteryCard(instruments, ui, actionHandler);
    buildSignalCard(instruments, ui);
    buildTxCard(instruments, ui, actionHandler);
    buildTimerCards(instruments, ui, actionHandler);
    buildChannelMonitor(
        DisplayConfig_isPortrait() ? ui.mainContent : instruments,
        ui,
        channelSwipeHandler
    );

    ui.touchHost = makePanel(ui.root, 8, 42,
        DisplayConfig_width() - 16,
        DisplayConfig_isPortrait() ? DisplayConfig_dockY() - 42 : 228);
    UiDashboardLayout_setVisible(ui.touchHost, false);
    buildQuickBar(ui, actionHandler);
}

void UiDashboardLayout_applyTheme(
    UiDashboardLayoutObjects &ui,
    UiThemeMode mode,
    UiAccentColor accent
) {
    UiDashboardTheme_apply(ui.root, mode, accent);
}

void UiDashboardLayout_setVisible(lv_obj_t *object, bool visible) {
    if (object == nullptr) return;
    const bool hidden = lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN);
    if (visible && hidden) {
        lv_obj_clear_flag(object, LV_OBJ_FLAG_HIDDEN);
    } else if (!visible && !hidden) {
        lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
    }
}

void UiDashboardLayout_applyFocus(
    UiDashboardLayoutObjects &ui,
    DashboardFocus focus
) {
    resetFocusObject(ui, ui.modelCard);
    resetFocusObject(ui, ui.batteryCard);
    resetFocusObject(ui, ui.txCard);
    resetFocusObject(ui, ui.channelMonitorCard);
    resetFocusObject(ui, ui.timerCards[0]);
    resetFocusObject(ui, ui.timerCards[1]);
    resetFocusObject(ui, ui.settingsButton);
    for (lv_obj_t *button : ui.quickButtons) resetFocusObject(ui, button);

    lv_obj_t *selected = focusObject(ui, focus);
    if (selected == nullptr) return;
    lv_obj_set_style_bg_color(selected, color(0x263952), 0);
    lv_obj_set_style_border_color(selected, color(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(selected, 2, 0);
}

void UiDashboardLayout_applyTimerFocus(
    UiDashboardLayoutObjects &ui,
    uint8_t timerIndex
) {
    if (timerIndex >= 2) return;
    resetFocusObject(ui, ui.timerCards[0]);
    resetFocusObject(ui, ui.timerCards[1]);
    lv_obj_t *selected = ui.timerCards[timerIndex];
    if (selected == nullptr) return;
    lv_obj_set_style_bg_color(selected, color(0x263952), 0);
    lv_obj_set_style_border_color(selected, color(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(selected, 2, 0);
}

void UiDashboardLayout_setSignal(
    UiDashboardLayoutObjects &ui,
    uint8_t linkQuality,
    bool online
) {
    for (int index = 0; index < 5; index++) {
        const bool active = online && linkQuality >= (index + 1) * 20;
        lv_obj_set_style_bg_color(
            ui.signalBars[index],
            color(active ? COLOR_GREEN : COLOR_TRACK),
            0
        );
    }
}

void UiDashboardLayout_setChannelConfigured(
    UiDashboardLayoutObjects &ui,
    uint8_t channel,
    bool configured
) {
    if (channel >= UI_DASHBOARD_CHANNEL_COUNT ||
        ui.channelBars[channel] == nullptr) return;
    lv_obj_set_style_bg_color(
        ui.channelBars[channel],
        color(configured ? COLOR_BLUE : 0x7A7D82),
        LV_PART_INDICATOR
    );
}

void UiDashboardLayout_setTimerState(
    UiDashboardLayoutObjects &ui,
    uint8_t timerIndex,
    ModelTimerMode mode,
    bool running,
    bool expired
) {
    if (timerIndex >= 2 || ui.dataStateLabels[timerIndex] == nullptr) return;
    (void)mode;
    (void)expired;
    lv_label_set_text(
        ui.dataStateLabels[timerIndex],
        running ? "RUNNING" : "STOPPED"
    );
    lv_obj_set_style_text_color(
        ui.dataStateLabels[timerIndex],
        color(running ? COLOR_GREEN : COLOR_MUTED),
        0
    );
}

void UiDashboardLayout_setDataCard(
    UiDashboardLayoutObjects &ui,
    uint8_t index,
    const char *title,
    const char *value,
    const char *state
) {
    if (index >= 2) return;
    if (ui.dataTitleLabels[index] != nullptr) {
        const char *next = title != nullptr ? title : "";
        if (strcmp(lv_label_get_text(ui.dataTitleLabels[index]), next) != 0) {
            lv_label_set_text(ui.dataTitleLabels[index], next);
        }
    }
    if (ui.dataValueLabels[index] != nullptr) {
        const char *next = value != nullptr ? value : "--";
        if (strcmp(lv_label_get_text(ui.dataValueLabels[index]), next) != 0) {
            lv_label_set_text(ui.dataValueLabels[index], next);
        }
    }
    if (ui.dataStateLabels[index] != nullptr) {
        const char *next = state != nullptr ? state : "";
        if (strcmp(lv_label_get_text(ui.dataStateLabels[index]), next) != 0) {
            lv_label_set_text(ui.dataStateLabels[index], next);
        }
        lv_obj_set_style_text_color(
            ui.dataStateLabels[index],
            color(COLOR_MUTED),
            0
        );
    }
}

void UiDashboardLayout_setQuickLabel(
    UiDashboardLayoutObjects &ui,
    uint8_t index,
    const char *label
) {
    if (index >= 4 || ui.quickLabels[index] == nullptr) return;
    const char *next = label != nullptr ? label : "";
    if (strcmp(lv_label_get_text(ui.quickLabels[index]), next) != 0) {
        lv_label_set_text(ui.quickLabels[index], next);
    }
    lv_obj_center(ui.quickLabels[index]);
}
