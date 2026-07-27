#include "UiDashboardLayout.h"

#include <stdio.h>

#include "DashboardAssets.h"
#include "DisplayConfig.h"
#include "UiGlobalActions.h"
#include "UiDashboardTheme.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_14);

namespace {

constexpr uint32_t COLOR_HEADER = 0x000000;
constexpr uint32_t COLOR_BACKGROUND_TOP = 0x131416;
constexpr uint32_t COLOR_BACKGROUND_BOTTOM = 0x101113;
constexpr uint32_t COLOR_PANEL = 0x1C1D1F;
constexpr uint32_t COLOR_PANEL_BORDER = 0x343538;
constexpr uint32_t COLOR_BUTTON = 0x363739;
constexpr uint32_t COLOR_TRACK = 0x3A3B3E;
constexpr uint32_t COLOR_TEXT = 0xF2F3F4;
constexpr uint32_t COLOR_MUTED = 0xA0A2A6;
constexpr uint32_t COLOR_BLUE = 0x4A92F7;
constexpr uint32_t COLOR_GREEN = 0x83B94B;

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

lv_obj_t *makeInnerButton(
    lv_obj_t *parent,
    const char *text,
    int x,
    int y,
    int width,
    int height
) {
    lv_obj_t *button = makePanel(parent, x, y, width, height, COLOR_BUTTON);
    lv_obj_set_style_border_width(button, 0, 0);
    lv_obj_set_style_radius(button, 3, 0);
    lv_obj_t *label = makeLabel(
        button,
        text,
        &lv_font_montserrat_10,
        COLOR_TEXT,
        0,
        0
    );
    lv_obj_center(label);
    return button;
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

void stylePositionBar(lv_obj_t *bar, uint32_t fill) {
    lv_bar_set_range(bar, 0, 2000);
    lv_bar_set_value(bar, 1000, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar, color(COLOR_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(bar, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, color(fill), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar, 0, LV_PART_INDICATOR);
}

void styleBatteryBar(lv_obj_t *bar) {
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

void buildHeader(
    UiDashboardLayoutObjects &ui,
    lv_event_cb_t actionHandler
) {
    lv_obj_t *header = makePanel(
        ui.root,
        0,
        0,
        DISPLAY_WIDTH,
        36,
        COLOR_HEADER
    );
    lv_obj_set_style_radius(header, 0, 0);
    lv_obj_set_style_border_width(header, 0, 0);

    makeLabel(header, "TX BATTERY", &lv_font_montserrat_10, COLOR_MUTED, 12, 3);
    ui.headerBatteryLabel = makeLabel(
        header,
        "--.-V",
        &lv_font_montserrat_14,
        COLOR_TEXT,
        12,
        15
    );
    makeLabel(header, "MODEL", &lv_font_montserrat_10, COLOR_MUTED, 104, 3);
    ui.headerModelLabel = makeLabel(
        header,
        "01: UNNAMED",
        &lv_font_montserrat_14,
        COLOR_TEXT,
        104,
        15
    );
    lv_obj_set_width(ui.headerModelLabel, 205);
    lv_label_set_long_mode(ui.headerModelLabel, LV_LABEL_LONG_MODE_DOTS);

    ui.settingsButton = makePanel(header, 316, 3, 34, 30, COLOR_HEADER);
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
        358,
        3
    );
    lv_obj_set_width(ui.timeLabel, 110);
    lv_obj_set_style_text_align(ui.timeLabel, LV_TEXT_ALIGN_RIGHT, 0);
    ui.dateLabel = makeLabel(
        header,
        "--- --, ----",
        &lv_font_montserrat_10,
        COLOR_MUTED,
        358,
        19
    );
    lv_obj_set_width(ui.dateLabel, 110);
    lv_obj_set_style_text_align(ui.dateLabel, LV_TEXT_ALIGN_RIGHT, 0);

    ui.clockButton = lv_obj_create(header);
    lv_obj_remove_style_all(ui.clockButton);
    lv_obj_set_pos(ui.clockButton, 354, 0);
    lv_obj_set_size(ui.clockButton, 122, 36);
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
    ui.modelCard = makePanel(ui.mainContent, 8, 4, 138, 228);
    makeClickable(
        ui.modelCard,
        UI_GLOBAL_ACTION_DASHBOARD_MODEL,
        actionHandler
    );
    makeLabel(ui.modelCard, "MODEL", &lv_font_montserrat_14, COLOR_TEXT, 12, 8);

    ui.modelImage = lv_image_create(ui.modelCard);
    lv_image_set_src(ui.modelImage, &sourceTxDashboardBuggy);
    lv_obj_set_pos(ui.modelImage, 5, 31);
    ui.modelLabel = makeLabel(
        ui.modelCard,
        "01: UNNAMED",
        &lv_font_montserrat_14,
        COLOR_TEXT,
        12,
        121
    );
    lv_obj_set_width(ui.modelLabel, 114);
    lv_label_set_long_mode(ui.modelLabel, LV_LABEL_LONG_MODE_DOTS);
    ui.vehicleDescriptionLabel = makeLabel(
        ui.modelCard,
        "ACTIVE PROFILE",
        &lv_font_montserrat_10,
        COLOR_MUTED,
        12,
        145
    );
    lv_obj_t *select = makeInnerButton(
        ui.modelCard,
        "MODEL SELECT",
        12,
        187,
        114,
        28
    );
    makeClickable(select, UI_GLOBAL_ACTION_DASHBOARD_MODEL, actionHandler);
}

void buildBatteryCard(lv_obj_t *parent, UiDashboardLayoutObjects &ui) {
    lv_obj_t *card = makePanel(parent, 0, 0, 76, 119);
    makeLabel(card, "BATTERY", &lv_font_montserrat_10, COLOR_TEXT, 9, 7);
    makeLabel(card, "TX", &lv_font_montserrat_10, COLOR_MUTED, 9, 25);
    ui.txVoltageLabel = makeLabel(
        card, "--.-V", &lv_font_montserrat_14, COLOR_TEXT, 25, 22
    );
    ui.txBatteryBar = lv_bar_create(card);
    lv_obj_set_pos(ui.txBatteryBar, 9, 43);
    lv_obj_set_size(ui.txBatteryBar, 58, 12);
    styleBatteryBar(ui.txBatteryBar);
    makeLabel(card, "RX", &lv_font_montserrat_10, COLOR_MUTED, 9, 65);
    ui.rxVoltageLabel = makeLabel(
        card, "--.-V", &lv_font_montserrat_14, COLOR_TEXT, 25, 62
    );
    ui.rxBatteryBar = lv_bar_create(card);
    lv_obj_set_pos(ui.rxBatteryBar, 9, 83);
    lv_obj_set_size(ui.rxBatteryBar, 58, 12);
    styleBatteryBar(ui.rxBatteryBar);
}

void buildSignalCard(lv_obj_t *parent, UiDashboardLayoutObjects &ui) {
    lv_obj_t *card = makePanel(parent, 81, 0, 76, 119);
    makeLabel(card, "SIGNAL", &lv_font_montserrat_10, COLOR_TEXT, 9, 7);
    ui.rssiLabel = makeLabel(
        card, "RSSI --", &lv_font_montserrat_14, COLOR_TEXT, 9, 27
    );
    ui.lqLabel = makeLabel(
        card, "LQ --%", &lv_font_montserrat_10, COLOR_MUTED, 9, 49
    );
    for (int index = 0; index < 5; index++) {
        ui.signalBars[index] = lv_obj_create(card);
        lv_obj_remove_style_all(ui.signalBars[index]);
        lv_obj_set_pos(ui.signalBars[index], 10 + index * 11, 98 - index * 5);
        lv_obj_set_size(ui.signalBars[index], 8, 7 + index * 5);
        lv_obj_set_style_bg_color(ui.signalBars[index], color(COLOR_TRACK), 0);
        lv_obj_set_style_bg_opa(ui.signalBars[index], LV_OPA_COVER, 0);
        lv_obj_set_style_radius(ui.signalBars[index], 0, 0);
    }
}

void buildTxCard(
    lv_obj_t *parent,
    UiDashboardLayoutObjects &ui,
    lv_event_cb_t actionHandler
) {
    ui.txCard = makePanel(parent, 162, 0, 76, 119);
    makeClickable(ui.txCard, UI_GLOBAL_ACTION_DASHBOARD_TX, actionHandler);
    makeLabel(ui.txCard, "TX", &lv_font_montserrat_10, COLOR_TEXT, 9, 7);
    makeLabel(ui.txCard, "PACKET", &lv_font_montserrat_10, COLOR_MUTED, 9, 25);
    ui.packetRateLabel = makeLabel(
        ui.txCard, "--", &lv_font_montserrat_14, COLOR_TEXT, 9, 38
    );
    lv_obj_set_width(ui.packetRateLabel, 58);
    lv_label_set_long_mode(ui.packetRateLabel, LV_LABEL_LONG_MODE_DOTS);
    makeLabel(ui.txCard, "POWER", &lv_font_montserrat_10, COLOR_MUTED, 9, 61);
    ui.txPowerLabel = makeLabel(
        ui.txCard, "--mW", &lv_font_montserrat_14, COLOR_TEXT, 9, 74
    );
    lv_obj_t *elrs = makeInnerButton(ui.txCard, "ELRS", 9, 96, 58, 17);
    makeClickable(elrs, UI_GLOBAL_ACTION_DASHBOARD_TX, actionHandler);
}

void buildTimerCards(
    lv_obj_t *parent,
    UiDashboardLayoutObjects &ui,
    lv_event_cb_t actionHandler
) {
    for (uint8_t index = 0; index < 2; index++) {
        ui.timerCards[index] = makePanel(
            parent,
            243,
            index == 0 ? 0 : 62,
            77,
            57
        );
        makeLabel(
            ui.timerCards[index],
            index == 0 ? "TIMER 1" : "TIMER 2",
            &lv_font_montserrat_10,
            COLOR_TEXT,
            8,
            5
        );
        ui.timerValueLabels[index] = makeLabel(
            ui.timerCards[index],
            index == 0 ? "00:00" : "05:00",
            &lv_font_montserrat_14,
            COLOR_TEXT,
            8,
            18
        );
        ui.timerStateLabels[index] = makeLabel(
            ui.timerCards[index],
            "STOPPED",
            &lv_font_montserrat_10,
            COLOR_MUTED,
            8,
            38
        );

        ui.timerTouchAreas[index] = lv_obj_create(ui.timerCards[index]);
        lv_obj_remove_style_all(ui.timerTouchAreas[index]);
        lv_obj_set_pos(ui.timerTouchAreas[index], 0, 0);
        lv_obj_set_size(ui.timerTouchAreas[index], 77, 57);
        lv_obj_set_style_bg_opa(ui.timerTouchAreas[index], LV_OPA_TRANSP, 0);
        makeClickable(
            ui.timerTouchAreas[index],
            index == 0
                ? UI_GLOBAL_ACTION_DASHBOARD_TIMER
                : UI_GLOBAL_ACTION_DASHBOARD_TIMER_2,
            actionHandler
        );
    }
}

void buildChannelMonitor(
    lv_obj_t *parent,
    UiDashboardLayoutObjects &ui,
    lv_event_cb_t swipeHandler
) {
    // Keep the card inside its 228 px parent. The previous 108 px height
    // extended four pixels past the parent and clipped the lower corners.
    lv_obj_t *card = makePanel(parent, 0, 124, 320, 104);
    makeLabel(
        card,
        "CHANNEL MONITOR",
        &lv_font_montserrat_10,
        COLOR_TEXT,
        9,
        6
    );
    for (int channel = 0; channel < UI_DASHBOARD_CHANNEL_COUNT; channel++) {
        const int x = 11 + channel * 25;
        lv_obj_t *label = makeLabel(
            card, "", &lv_font_montserrat_10, COLOR_MUTED, x, 22
        );
        lv_obj_set_width(label, 15);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text_fmt(label, "%d", channel + 1);
        ui.channelBars[channel] = lv_bar_create(card);
        lv_obj_set_pos(ui.channelBars[channel], x + 2, 38);
        lv_obj_set_size(ui.channelBars[channel], 11, 58);
        stylePositionBar(
            ui.channelBars[channel],
            channel < 2 ? COLOR_BLUE : 0x7A7D82
        );
    }

    lv_obj_t *swipeCapture = lv_obj_create(card);
    lv_obj_remove_style_all(swipeCapture);
    lv_obj_set_pos(swipeCapture, 0, 0);
    lv_obj_set_size(swipeCapture, 320, 104);
    lv_obj_set_style_bg_opa(swipeCapture, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(swipeCapture, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(swipeCapture, swipeHandler, LV_EVENT_ALL, nullptr);
}

void buildQuickBar(
    UiDashboardLayoutObjects &ui,
    lv_event_cb_t actionHandler
) {
    static const char *const LABELS[4] = {
        "+  TRIM / SUB-TRIM",
        LV_SYMBOL_EYE_OPEN "  SERVO VIEW",
        LV_SYMBOL_REFRESH "  DR / EXPO",
        LV_SYMBOL_LIST "  MIXERS"
    };
    static const int ACTIONS[4] = {
        UI_GLOBAL_ACTION_DASHBOARD_TRIM,
        UI_GLOBAL_ACTION_DASHBOARD_SERVO,
        UI_GLOBAL_ACTION_DASHBOARD_EXPO,
        UI_GLOBAL_ACTION_DASHBOARD_MIXERS
    };
    for (int index = 0; index < 4; index++) {
        ui.quickButtons[index] = makePanel(
            ui.root,
            8 + index * 117,
            276,
            112,
            38
        );
        makeClickable(ui.quickButtons[index], ACTIONS[index], actionHandler);
        lv_obj_t *label = makeLabel(
            ui.quickButtons[index],
            LABELS[index],
            &lv_font_montserrat_10,
            COLOR_TEXT,
            0,
            0
        );
        lv_obj_center(label);
    }
}

lv_obj_t *focusObject(
    UiDashboardLayoutObjects &ui,
    DashboardFocus focus
) {
    switch (focus) {
        case DASH_FOCUS_MODEL: return ui.modelCard;
        case DASH_FOCUS_TX: return ui.txCard;
        case DASH_FOCUS_TIMER: return ui.timerCards[0];
        case DASH_FOCUS_TRIM: return ui.quickButtons[0];
        case DASH_FOCUS_SERVO: return ui.quickButtons[1];
        case DASH_FOCUS_EXPO: return ui.quickButtons[2];
        case DASH_FOCUS_MIXERS: return ui.quickButtons[3];
        case DASH_FOCUS_SETTINGS: return ui.settingsButton;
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
    lv_obj_set_size(ui.root, DISPLAY_WIDTH, DISPLAY_HEIGHT);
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
    lv_obj_set_size(ui.mainContent, DISPLAY_WIDTH, 234);
    lv_obj_clear_flag(ui.mainContent, LV_OBJ_FLAG_SCROLLABLE);
    buildModelCard(ui, actionHandler);

    lv_obj_t *instruments = lv_obj_create(ui.mainContent);
    lv_obj_remove_style_all(instruments);
    lv_obj_set_pos(instruments, 152, 4);
    lv_obj_set_size(instruments, 320, 228);
    lv_obj_clear_flag(instruments, LV_OBJ_FLAG_SCROLLABLE);
    buildBatteryCard(instruments, ui);
    buildSignalCard(instruments, ui);
    buildTxCard(instruments, ui, actionHandler);
    buildTimerCards(instruments, ui, actionHandler);
    buildChannelMonitor(instruments, ui, channelSwipeHandler);

    ui.touchHost = makePanel(ui.root, 8, 42, 464, 228);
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
    if (visible) lv_obj_clear_flag(object, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

void UiDashboardLayout_applyFocus(
    UiDashboardLayoutObjects &ui,
    DashboardFocus focus
) {
    resetFocusObject(ui, ui.modelCard);
    resetFocusObject(ui, ui.txCard);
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

void UiDashboardLayout_setTimerState(
    UiDashboardLayoutObjects &ui,
    uint8_t timerIndex,
    ModelTimerMode mode,
    bool running,
    bool expired
) {
    if (timerIndex >= 2 || ui.timerStateLabels[timerIndex] == nullptr) return;
    (void)mode;
    (void)expired;
    lv_label_set_text(
        ui.timerStateLabels[timerIndex],
        running ? "RUNNING" : "STOPPED"
    );
    lv_obj_set_style_text_color(
        ui.timerStateLabels[timerIndex],
        color(running ? COLOR_GREEN : COLOR_MUTED),
        0
    );
}
