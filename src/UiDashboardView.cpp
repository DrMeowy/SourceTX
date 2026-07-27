#include "UiDashboardView.h"

#include <stdio.h>

#include "ChannelValueUtils.h"
#include "ModelImageCatalog.h"
#include "UiDashboardLayout.h"
#include "UiDashboardTouchView.h"
#include "UiGlobalActions.h"

namespace {

UiDashboardLayoutObjects ui;
UiDashboardView_ActivateFn activateCallback = nullptr;
UiDashboardView_FocusFn focusCallback = nullptr;
DashboardFocus currentFocus = DASH_FOCUS_NONE;
bool touchPageVisible = false;
bool channelSwipeTracking = false;
lv_point_t channelSwipeStart = {0, 0};

DashboardFocus focusForAction(int action) {
    switch (action) {
        case UI_GLOBAL_ACTION_DASHBOARD_MODEL: return DASH_FOCUS_MODEL;
        case UI_GLOBAL_ACTION_DASHBOARD_TX: return DASH_FOCUS_TX;
        case UI_GLOBAL_ACTION_DASHBOARD_TIMER:
        case UI_GLOBAL_ACTION_DASHBOARD_TIMER_2:
        case UI_GLOBAL_ACTION_DASHBOARD_TIMER_1_RESET:
        case UI_GLOBAL_ACTION_DASHBOARD_TIMER_2_RESET:
        case UI_GLOBAL_ACTION_DASHBOARD_TIMER_SETTINGS:
            return DASH_FOCUS_TIMER;
        case UI_GLOBAL_ACTION_DASHBOARD_TRIM: return DASH_FOCUS_TRIM;
        case UI_GLOBAL_ACTION_DASHBOARD_SERVO: return DASH_FOCUS_SERVO;
        case UI_GLOBAL_ACTION_DASHBOARD_EXPO: return DASH_FOCUS_EXPO;
        case UI_GLOBAL_ACTION_DASHBOARD_MIXERS: return DASH_FOCUS_MIXERS;
        case UI_GLOBAL_ACTION_DASHBOARD_SETTINGS:
            return DASH_FOCUS_SETTINGS;
        default: return DASH_FOCUS_NONE;
    }
}

bool isBottomAction(int action) {
    return action == UI_GLOBAL_ACTION_DASHBOARD_TRIM ||
        action == UI_GLOBAL_ACTION_DASHBOARD_SERVO ||
        action == UI_GLOBAL_ACTION_DASHBOARD_EXPO ||
        action == UI_GLOBAL_ACTION_DASHBOARD_MIXERS;
}

bool isTimerAction(int action) {
    return action == UI_GLOBAL_ACTION_DASHBOARD_TIMER ||
        action == UI_GLOBAL_ACTION_DASHBOARD_TIMER_2;
}

bool releaseInside(lv_event_t *event, int slop = 0) {
    lv_indev_t *indev = lv_event_get_indev(event);
    lv_obj_t *target = lv_event_get_current_target_obj(event);
    if (indev == nullptr || target == nullptr) return false;
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(target, &area);
    return point.x >= area.x1 - slop && point.x <= area.x2 + slop &&
        point.y >= area.y1 - slop && point.y <= area.y2 + slop;
}

void handleActionInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    const int action = (int)(intptr_t)lv_event_get_user_data(event);
    if (code == LV_EVENT_PRESSED) {
        currentFocus = focusForAction(action);
        UiDashboardLayout_applyFocus(ui, currentFocus);
        if (action == UI_GLOBAL_ACTION_DASHBOARD_TIMER) {
            UiDashboardLayout_applyTimerFocus(ui, 0);
        } else if (action == UI_GLOBAL_ACTION_DASHBOARD_TIMER_2) {
            UiDashboardLayout_applyTimerFocus(ui, 1);
        }
        if (focusCallback != nullptr) focusCallback(action);
        return;
    }
    if (isTimerAction(action)) {
        if (activateCallback == nullptr) return;
        if (code == LV_EVENT_SINGLE_CLICKED) {
            activateCallback(action);
        } else if (code == LV_EVENT_DOUBLE_CLICKED) {
            activateCallback(
                action == UI_GLOBAL_ACTION_DASHBOARD_TIMER
                    ? UI_GLOBAL_ACTION_DASHBOARD_TIMER_1_RESET
                    : UI_GLOBAL_ACTION_DASHBOARD_TIMER_2_RESET
            );
        } else if (code == LV_EVENT_LONG_PRESSED) {
            activateCallback(UI_GLOBAL_ACTION_DASHBOARD_TIMER_SETTINGS);
        }
        return;
    }
    if (
        code == LV_EVENT_RELEASED &&
        releaseInside(event, isBottomAction(action) ? 9 : 3) &&
        activateCallback != nullptr
    ) {
        activateCallback(action);
    }
}

void showLiveOutputs() {
    touchPageVisible = false;
    UiDashboardTouchView_hide();
    UiDashboardLayout_setVisible(ui.touchHost, false);
    UiDashboardLayout_setVisible(ui.mainContent, true);
}

void showTouchChannels() {
    touchPageVisible = true;
    UiDashboardLayout_setVisible(ui.mainContent, false);
    UiDashboardLayout_setVisible(ui.touchHost, true);
    UiDashboardTouchView_show();
}

void toggleChannelPage() {
    if (touchPageVisible) showLiveOutputs();
    else showTouchChannels();
}

void handleChannelSwipe(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (
        code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING &&
        code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST
    ) return;
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr) return;
    if (code == LV_EVENT_PRESS_LOST) {
        channelSwipeTracking = false;
        return;
    }

    lv_point_t point;
    lv_indev_get_point(indev, &point);
    if (code == LV_EVENT_PRESSED) {
        channelSwipeStart = point;
        channelSwipeTracking = true;
        return;
    }
    if (!channelSwipeTracking) return;

    const int dx = point.x - channelSwipeStart.x;
    const int dy = point.y - channelSwipeStart.y;
    const int horizontal = dx < 0 ? -dx : dx;
    const int vertical = dy < 0 ? -dy : dy;
    if (horizontal >= 28 && horizontal > vertical + 8) {
        channelSwipeTracking = false;
        lv_indev_wait_release(indev);
        lv_event_stop_processing(event);
        toggleChannelPage();
    } else if (code == LV_EVENT_RELEASED) {
        channelSwipeTracking = false;
        if (
            horizontal < 12 && vertical < 12 &&
            activateCallback != nullptr
        ) {
            activateCallback(UI_GLOBAL_ACTION_DASHBOARD_CHANNEL_MONITOR);
        }
    }
}

void formatTimer(uint32_t seconds, char *text, size_t textSize) {
    const uint32_t hours = seconds / 3600U;
    const uint32_t minutes = (seconds / 60U) % 60U;
    const uint32_t remaining = seconds % 60U;
    if (hours > 0) {
        snprintf(
            text,
            textSize,
            "%lu:%02lu:%02lu",
            (unsigned long)hours,
            (unsigned long)minutes,
            (unsigned long)remaining
        );
    } else {
        snprintf(
            text,
            textSize,
            "%02lu:%02lu",
            (unsigned long)minutes,
            (unsigned long)remaining
        );
    }
}

}  // namespace

void UiDashboardView_begin(lv_obj_t *parent) {
    if (parent == nullptr || ui.root != nullptr) return;
    UiDashboardLayout_build(
        parent,
        ui,
        handleActionInput,
        handleChannelSwipe
    );
    UiDashboardTouchView_begin(ui.touchHost, 464, 228);
    UiDashboardTouchView_setSwipeCallback(toggleChannelPage);
    UiDashboardTouchView_hide();

    UiDashboardView_setModel(
        1,
        "UNNAMED",
        "ACTIVE PROFILE",
        MODEL_IMAGE_BUGGY
    );
    UiDashboardView_setClock("--:-- --", "--- --, ----");
    UiDashboardView_setTxBattery(0.0f, 0, false);
    ModelTimerSnapshot timer1;
    ModelTimerSnapshot timer2;
    timer2.mode = MODEL_TIMER_COUNT_DOWN;
    timer2.displaySeconds = 300;
    UiDashboardView_setTimer(0, timer1);
    UiDashboardView_setTimer(1, timer2);
    TelemetryState telemetry;
    UiDashboardView_setTelemetry(telemetry, "--");
    UiDashboardLayout_applyFocus(ui, currentFocus);
}

void UiDashboardView_setActivateCallback(
    UiDashboardView_ActivateFn callback
) {
    activateCallback = callback;
}

void UiDashboardView_setFocusCallback(UiDashboardView_FocusFn callback) {
    focusCallback = callback;
}

void UiDashboardView_show() {
    if (touchPageVisible) showTouchChannels();
    UiDashboardLayout_setVisible(ui.root, true);
}

void UiDashboardView_hide() {
    UiDashboardLayout_setVisible(ui.root, false);
}

bool UiDashboardView_isVisible() {
    return ui.root != nullptr &&
        !lv_obj_has_flag(ui.root, LV_OBJ_FLAG_HIDDEN);
}

void UiDashboardView_setFocus(DashboardFocus focus) {
    currentFocus = focus;
    UiDashboardLayout_applyFocus(ui, currentFocus);
}

void UiDashboardView_setModel(
    uint8_t modelIndex,
    const char *modelName,
    const char *vehicleDescription,
    ModelImageId imageId
) {
    const char *name = modelName;
    if (name == nullptr || name[0] == '\0') name = "UNNAMED";
    char text[64];
    snprintf(text, sizeof(text), "%02u: %s", modelIndex, name);
    if (ui.modelLabel != nullptr) lv_label_set_text(ui.modelLabel, text);
    if (ui.headerModelLabel != nullptr) {
        lv_label_set_text(ui.headerModelLabel, text);
    }
    if (ui.vehicleDescriptionLabel != nullptr) {
        lv_label_set_text(
            ui.vehicleDescriptionLabel,
            vehicleDescription != nullptr && vehicleDescription[0] != '\0'
                ? vehicleDescription
                : "ACTIVE PROFILE"
        );
        lv_obj_set_width(ui.vehicleDescriptionLabel, 114);
        lv_label_set_long_mode(
            ui.vehicleDescriptionLabel,
            LV_LABEL_LONG_MODE_DOTS
        );
    }
    if (ui.modelImage != nullptr) {
        lv_image_set_src(ui.modelImage, ModelImageCatalog_image(imageId));
    }
    UiDashboardTouchView_reload();
}

void UiDashboardView_setClock(const char *timeText, const char *dateText) {
    if (ui.timeLabel != nullptr) {
        lv_label_set_text(
            ui.timeLabel,
            timeText == nullptr ? "--:-- --" : timeText
        );
    }
    if (ui.dateLabel != nullptr) {
        lv_label_set_text(
            ui.dateLabel,
            dateText == nullptr ? "--- --, ----" : dateText
        );
    }
}

void UiDashboardView_setTxBattery(
    float voltage,
    uint8_t percent,
    bool valid
) {
    char text[16];
    if (valid) snprintf(text, sizeof(text), "%.1fV", voltage);
    else snprintf(text, sizeof(text), "--.-V");
    if (ui.headerBatteryLabel != nullptr) {
        lv_label_set_text(ui.headerBatteryLabel, text);
    }
    if (ui.txVoltageLabel != nullptr) lv_label_set_text(ui.txVoltageLabel, text);
    if (ui.txBatteryBar != nullptr) {
        lv_bar_set_value(ui.txBatteryBar, valid ? percent : 0, LV_ANIM_OFF);
    }
}

void UiDashboardView_setTimer(
    uint8_t timerIndex,
    const ModelTimerSnapshot &timer
) {
    if (timerIndex >= 2 || ui.timerValueLabels[timerIndex] == nullptr) return;
    char value[16];
    formatTimer(timer.displaySeconds, value, sizeof(value));
    lv_label_set_text(ui.timerValueLabels[timerIndex], value);
    UiDashboardLayout_setTimerState(
        ui,
        timerIndex,
        timer.mode,
        timer.running,
        timer.expired
    );
}

void UiDashboardView_setTelemetry(
    const TelemetryState &telemetry,
    const char *packetRateText
) {
    char text[24];
    if (telemetry.online) {
        snprintf(text, sizeof(text), "%d dBm", telemetry.rssi);
        lv_label_set_text(ui.rssiLabel, text);
        snprintf(text, sizeof(text), "LQ %u%%", telemetry.lq);
        lv_label_set_text(ui.lqLabel, text);
        if (telemetry.txPowerMw > 0) {
            snprintf(text, sizeof(text), "%umW", telemetry.txPowerMw);
            lv_label_set_text(ui.txPowerLabel, text);
        } else {
            lv_label_set_text(ui.txPowerLabel, "--mW");
        }
    } else {
        lv_label_set_text(ui.rssiLabel, "NO LINK");
        lv_label_set_text(ui.lqLabel, "LQ --%");
        lv_label_set_text(ui.txPowerLabel, "--mW");
    }
    lv_label_set_text(
        ui.packetRateLabel,
        !telemetry.online || packetRateText == nullptr ||
            packetRateText[0] == '\0'
            ? "--"
            : packetRateText
    );
    UiDashboardLayout_setSignal(ui, telemetry.lq, telemetry.online);

    if (telemetry.online && telemetry.receiverVoltageMv > 0) {
        snprintf(
            text,
            sizeof(text),
            "%.1fV",
            telemetry.receiverVoltageMv / 1000.0f
        );
        lv_label_set_text(ui.rxVoltageLabel, text);
        lv_bar_set_value(
            ui.rxBatteryBar,
            telemetry.receiverRemainingPercent,
            LV_ANIM_OFF
        );
    } else {
        lv_label_set_text(ui.rxVoltageLabel, "--.-V");
        lv_bar_set_value(ui.rxBatteryBar, 0, LV_ANIM_OFF);
    }
}

void UiDashboardView_setChannels(const uint16_t *channels, size_t count) {
    if (channels == nullptr) return;
    const size_t available = count < UI_DASHBOARD_CHANNEL_COUNT
        ? count
        : UI_DASHBOARD_CHANNEL_COUNT;
    for (size_t channel = 0; channel < available; channel++) {
        if (ui.channelBars[channel] == nullptr) continue;
        lv_bar_set_value(
            ui.channelBars[channel],
            ChannelValueUtils_toPositionMeter(channels[channel]),
            LV_ANIM_OFF
        );
    }
}

void UiDashboardView_applyTheme(UiThemeMode mode, UiAccentColor accent) {
    UiDashboardLayout_applyTheme(ui, mode, accent);
    UiDashboardLayout_applyFocus(ui, currentFocus);
}
