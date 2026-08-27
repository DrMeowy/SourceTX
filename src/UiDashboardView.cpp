#include "UiDashboardView.h"

#include <stdio.h>
#include <string.h>

#include "ChannelValueUtils.h"
#include "DashboardConfigUtils.h"
#include "DisplayConfig.h"
#include "GpsLapTimer.h"
#include "ModelImageCatalog.h"
#include "ModelSignalProcessor.h"
#include "SourceTxDefaults.h"
#include "TelemetrySessionLogger.h"
#include "TelemetryUnits.h"
#include "UiDashboardLayout.h"
#include "UiDashboardTouchView.h"
#include "UiGlobalActions.h"

namespace {

UiDashboardLayoutObjects ui;
UiDashboardView_ActivateFn activateCallback = nullptr;
UiDashboardView_FocusFn focusCallback = nullptr;
DashboardFocus currentFocus = DASH_FOCUS_NONE;
int touchFocusedAction = -1;
bool touchPageVisible = false;
bool channelSwipeTracking = false;
lv_point_t channelSwipeStart = {0, 0};
uint16_t configuredChannelMask = 0;
bool configuredChannelMaskKnown = false;
DashboardConfig dashboardConfig;
ModelTimerSnapshot timerSnapshots[2];
TelemetryState telemetrySnapshot;
char cachedTimeText[16] = "";
char cachedDateText[20] = "";
char cachedBatteryText[16] = "";
char cachedTimerText[2][16] = {{0}};
char cachedRssiText[24] = "";
char cachedLqText[24] = "";
char cachedTxPowerText[24] = "";
char cachedPacketRateText[24] = "";
char cachedRxVoltageText[24] = "";
int16_t cachedTxBatteryPercent = -1;
int16_t cachedRxBatteryPercent = -1;
int8_t cachedSignalBars = -1;
int8_t cachedTimerMode[2] = {-1, -1};
int8_t cachedTimerRunning[2] = {-1, -1};
int8_t cachedTimerExpired[2] = {-1, -1};
int16_t cachedChannelPixels[UI_DASHBOARD_CHANNEL_COUNT] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
};
constexpr int DASHBOARD_CHANNEL_BAR_STEPS = 56;

bool replaceCachedText(
    char *stored,
    size_t capacity,
    const char *value
) {
    if (stored == nullptr || capacity == 0) return false;
    if (value == nullptr) value = "";
    if (strncmp(stored, value, capacity) == 0 &&
        strnlen(value, capacity) < capacity) return false;
    snprintf(stored, capacity, "%s", value);
    return true;
}

void setLabelTextIfChanged(
    lv_obj_t *label,
    char *stored,
    size_t capacity,
    const char *value
) {
    if (replaceCachedText(stored, capacity, value) && label != nullptr) {
        lv_label_set_text(label, stored);
    }
}

void resetLiveDataCaches() {
    cachedTimeText[0] = '\0';
    cachedDateText[0] = '\0';
    cachedBatteryText[0] = '\0';
    cachedRssiText[0] = '\0';
    cachedLqText[0] = '\0';
    cachedTxPowerText[0] = '\0';
    cachedPacketRateText[0] = '\0';
    cachedRxVoltageText[0] = '\0';
    cachedTxBatteryPercent = -1;
    cachedRxBatteryPercent = -1;
    cachedSignalBars = -1;
    for (int index = 0; index < 2; index++) {
        cachedTimerText[index][0] = '\0';
        cachedTimerMode[index] = -1;
        cachedTimerRunning[index] = -1;
        cachedTimerExpired[index] = -1;
    }
    for (int index = 0; index < UI_DASHBOARD_CHANNEL_COUNT; index++) {
        cachedChannelPixels[index] = -1;
    }
}

DashboardFocus focusForAction(int action) {
    switch (action) {
        case UI_GLOBAL_ACTION_DASHBOARD_MODEL: return DASH_FOCUS_MODEL;
        case UI_GLOBAL_ACTION_DASHBOARD_BATTERY: return DASH_FOCUS_BATTERY;
        case UI_GLOBAL_ACTION_DASHBOARD_TX: return DASH_FOCUS_TX;
        case UI_GLOBAL_ACTION_DASHBOARD_CARD_1:
        case UI_GLOBAL_ACTION_DASHBOARD_CARD_2:
        case UI_GLOBAL_ACTION_DASHBOARD_TIMER_1_RESET:
        case UI_GLOBAL_ACTION_DASHBOARD_TIMER_2_RESET:
        case UI_GLOBAL_ACTION_DASHBOARD_TIMER_SETTINGS:
            return DASH_FOCUS_TIMER;
        case UI_GLOBAL_ACTION_DASHBOARD_QUICK_1: return DASH_FOCUS_TRIM;
        case UI_GLOBAL_ACTION_DASHBOARD_QUICK_2: return DASH_FOCUS_SERVO;
        case UI_GLOBAL_ACTION_DASHBOARD_QUICK_3: return DASH_FOCUS_EXPO;
        case UI_GLOBAL_ACTION_DASHBOARD_QUICK_4: return DASH_FOCUS_MIXERS;
        case UI_GLOBAL_ACTION_DASHBOARD_CHANNEL_MONITOR:
            return DASH_FOCUS_CHANNEL_MONITOR;
        case UI_GLOBAL_ACTION_DASHBOARD_SETTINGS:
            return DASH_FOCUS_SETTINGS;
        default: return DASH_FOCUS_NONE;
    }
}

bool isBottomAction(int action) {
    return action >= UI_GLOBAL_ACTION_DASHBOARD_QUICK_1 &&
        action <= UI_GLOBAL_ACTION_DASHBOARD_QUICK_4;
}

bool isTimerAction(int action) {
    if (action < UI_GLOBAL_ACTION_DASHBOARD_CARD_1 ||
        action > UI_GLOBAL_ACTION_DASHBOARD_CARD_2) return false;
    const DashboardCardType type = dashboardConfig.cards[
        action - UI_GLOBAL_ACTION_DASHBOARD_CARD_1];
    return type == DASHBOARD_CARD_TIMER_1 ||
        type == DASHBOARD_CARD_TIMER_2;
}

uint8_t timerIndexForCardAction(int action) {
    if (action < UI_GLOBAL_ACTION_DASHBOARD_CARD_1 ||
        action > UI_GLOBAL_ACTION_DASHBOARD_CARD_2) return 0;
    return dashboardConfig.cards[
        action - UI_GLOBAL_ACTION_DASHBOARD_CARD_1] == DASHBOARD_CARD_TIMER_2
        ? 1 : 0;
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
        if (action == touchFocusedAction) return;
        touchFocusedAction = action;
        currentFocus = focusForAction(action);
        UiDashboardLayout_applyFocus(ui, currentFocus);
        if (isTimerAction(action)) {
            UiDashboardLayout_applyTimerFocus(
                ui,
                action - UI_GLOBAL_ACTION_DASHBOARD_CARD_1
            );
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
                timerIndexForCardAction(action) == 0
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
        touchFocusedAction = UI_GLOBAL_ACTION_DASHBOARD_CHANNEL_MONITOR;
        currentFocus = DASH_FOCUS_CHANNEL_MONITOR;
        UiDashboardLayout_applyFocus(ui, currentFocus);
        if (focusCallback != nullptr) {
            focusCallback(UI_GLOBAL_ACTION_DASHBOARD_CHANNEL_MONITOR);
        }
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

void formatLap(uint32_t milliseconds, char *text, size_t textSize) {
    if (milliseconds == 0) {
        snprintf(text, textSize, "--:--");
        return;
    }
    const uint32_t minutes = milliseconds / 60000U;
    const uint32_t seconds = (milliseconds / 1000U) % 60U;
    const uint32_t tenths = (milliseconds / 100U) % 10U;
    snprintf(
        text,
        textSize,
        "%lu:%02lu.%lu",
        (unsigned long)minutes,
        (unsigned long)seconds,
        (unsigned long)tenths
    );
}

void refreshDataCard(uint8_t cardIndex) {
    if (cardIndex >= 2) return;
    const DashboardCardType type = dashboardConfig.cards[cardIndex];
    char value[20] = "--";
    char state[20] = "OFFLINE";

    if (type == DASHBOARD_CARD_TIMER_1 || type == DASHBOARD_CARD_TIMER_2) {
        const uint8_t timerIndex = type == DASHBOARD_CARD_TIMER_2 ? 1 : 0;
        const ModelTimerSnapshot &timer = timerSnapshots[timerIndex];
        formatTimer(timer.displaySeconds, value, sizeof(value));
        snprintf(state, sizeof(state), "%s", timer.running ? "RUNNING" : "STOPPED");
        UiDashboardLayout_setDataCard(
            ui,
            cardIndex,
            DashboardConfig_cardLabel(type),
            value,
            state
        );
        UiDashboardLayout_setTimerState(
            ui,
            cardIndex,
            timer.mode,
            timer.running,
            timer.expired
        );
        return;
    }

    const bool online = telemetrySnapshot.online;
    if (type == DASHBOARD_CARD_GPS_SPEED) {
        if (online && telemetrySnapshot.gpsSeen && telemetrySnapshot.satellites > 0) {
            snprintf(value, sizeof(value), "%.1f", TelemetryUnits::speed(
                telemetrySnapshot.groundSpeedDeciKph));
            snprintf(state, sizeof(state), "%s", TelemetryUnits::speedUnit());
        } else if (online) {
            snprintf(state, sizeof(state), "%s",
                telemetrySnapshot.gpsSeen ? "NO FIX" : "NO GPS");
        }
    } else if (type == DASHBOARD_CARD_MAX_SPEED) {
        const TelemetrySessionSnapshot session = TelemetrySessionLogger_snapshot();
        if (session.maximumSpeedDeciKph > 0) {
            snprintf(value, sizeof(value), "%.1f", TelemetryUnits::speed(
                session.maximumSpeedDeciKph));
            snprintf(state, sizeof(state), "%s", TelemetryUnits::speedUnit());
        } else {
            snprintf(state, sizeof(state), "NO RUN");
        }
    } else if (type == DASHBOARD_CARD_VEHICLE_VOLTAGE) {
        if (online && telemetrySnapshot.receiverBatteryValid) {
            snprintf(value, sizeof(value), "%.1fV",
                telemetrySnapshot.receiverVoltageMv / 1000.0f);
            snprintf(state, sizeof(state), "%u%%",
                telemetrySnapshot.receiverRemainingPercent);
        } else if (online) {
            snprintf(state, sizeof(state), "NO RX");
        }
    } else if (type == DASHBOARD_CARD_LINK_QUALITY) {
        if (online) {
            snprintf(value, sizeof(value), "%u%%", telemetrySnapshot.lq);
            snprintf(state, sizeof(state), "%d dBm", telemetrySnapshot.rssi);
        }
    } else if (type == DASHBOARD_CARD_TEMPERATURE) {
        if (online && telemetrySnapshot.temperatureSeen) {
            TelemetryUnits::formatTemperature(
                telemetrySnapshot.temperatureDeciC, value, sizeof(value));
            snprintf(state, sizeof(state), "ESC/MTR");
        } else if (online) {
            snprintf(state, sizeof(state), "NO SNSR");
        }
    } else if (type == DASHBOARD_CARD_RPM) {
        if (online && telemetrySnapshot.rpmSeen) {
            snprintf(value, sizeof(value), "%lu",
                (unsigned long)telemetrySnapshot.motorRpm);
            snprintf(state, sizeof(state), "RPM");
        } else if (online) {
            snprintf(state, sizeof(state), "NO SNSR");
        }
    } else if (type == DASHBOARD_CARD_CURRENT) {
        if (online && telemetrySnapshot.receiverBatteryValid) {
            snprintf(value, sizeof(value), "%.1fA",
                telemetrySnapshot.receiverCurrentMa / 1000.0f);
            snprintf(state, sizeof(state), "LIVE");
        } else if (online) {
            snprintf(state, sizeof(state), "NO RX");
        }
    } else if (type == DASHBOARD_CARD_CAPACITY) {
        if (online && telemetrySnapshot.receiverBatteryValid) {
            snprintf(value, sizeof(value), "%lu",
                (unsigned long)telemetrySnapshot.receiverCapacityMah);
            snprintf(state, sizeof(state), "mAh USED");
        } else if (online) {
            snprintf(state, sizeof(state), "NO RX");
        }
    } else if (type == DASHBOARD_CARD_BEST_LAP) {
        const GpsLapTimerSnapshot lap = GpsLapTimer_snapshot();
        formatLap(lap.bestLapMs, value, sizeof(value));
        snprintf(state, sizeof(state), lap.bestLapMs > 0
            ? "BEST LAP" : (lap.gateSet ? "NO LAPS" : "NO GATE"));
    }

    UiDashboardLayout_setDataCard(
        ui,
        cardIndex,
        DashboardConfig_cardLabel(type),
        value,
        state
    );
}

void refreshDashboardConfiguration() {
    for (uint8_t index = 0; index < 2; index++) refreshDataCard(index);
    for (uint8_t index = 0; index < 4; index++) {
        UiDashboardLayout_setQuickLabel(
            ui,
            index,
            DashboardConfig_shortcutLabel(dashboardConfig.shortcuts[index])
        );
    }
}

}  // namespace

void UiDashboardView_begin(lv_obj_t *parent) {
    if (parent == nullptr || ui.root != nullptr) return;
    resetLiveDataCaches();
    UiDashboardLayout_build(
        parent,
        ui,
        handleActionInput,
        handleChannelSwipe
    );
    UiDashboardTouchView_begin(ui.touchHost,
        DisplayConfig_width() - 16,
        DisplayConfig_isPortrait() ? DisplayConfig_dockY() - 42 : 228);
    UiDashboardTouchView_setSwipeCallback(toggleChannelPage);
    UiDashboardTouchView_hide();

    UiDashboardView_setModel(
        1,
        "UNNAMED",
        "NO DESCRIPTION",
        MODEL_IMAGE_BUGGY
    );
    UiDashboardView_setClock("--:-- --", "--- --, ----");
    UiDashboardView_setTxBattery(0.0f, 0, false);
    ModelTimerSnapshot timer1;
    ModelTimerSnapshot timer2;
    timer2.mode = MODEL_TIMER_COUNT_DOWN;
    timer2.displaySeconds = SourceTxDefaults::MODEL_TIMER_2_DURATION_SECONDS;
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

void UiDashboardView_release() {
    UiDashboardTouchView_release();
    if (ui.root != nullptr) lv_obj_delete(ui.root);
    ui = UiDashboardLayoutObjects();
    touchFocusedAction = -1;
    touchPageVisible = false;
    channelSwipeTracking = false;
}

void UiDashboardView_setFocus(DashboardFocus focus) {
    if (focus == currentFocus && touchFocusedAction < 0) return;
    touchFocusedAction = -1;
    currentFocus = focus;
    UiDashboardLayout_applyFocus(ui, currentFocus);
}

void UiDashboardView_setConfiguration(const DashboardConfig &configuration) {
    dashboardConfig = configuration;
    refreshDashboardConfiguration();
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
                : "NO DESCRIPTION"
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
    setLabelTextIfChanged(
        ui.timeLabel,
        cachedTimeText,
        sizeof(cachedTimeText),
        timeText == nullptr ? "--:-- --" : timeText
    );
    setLabelTextIfChanged(
        ui.dateLabel,
        cachedDateText,
        sizeof(cachedDateText),
        dateText == nullptr ? "--- --, ----" : dateText
    );
}

void UiDashboardView_setTxBattery(
    float voltage,
    uint8_t percent,
    bool valid
) {
    char text[16];
    if (valid) snprintf(text, sizeof(text), "%.1fV", voltage);
    else snprintf(text, sizeof(text), "--.-V");
    if (replaceCachedText(
            cachedBatteryText,
            sizeof(cachedBatteryText),
            text
        )) {
        if (ui.headerBatteryLabel != nullptr) {
            lv_label_set_text(ui.headerBatteryLabel, cachedBatteryText);
        }
        if (ui.txVoltageLabel != nullptr) {
            lv_label_set_text(ui.txVoltageLabel, cachedBatteryText);
        }
    }
    const int16_t displayedPercent = valid ? percent : 0;
    if (ui.txBatteryBar != nullptr &&
        displayedPercent != cachedTxBatteryPercent) {
        cachedTxBatteryPercent = displayedPercent;
        lv_bar_set_value(ui.txBatteryBar, displayedPercent, LV_ANIM_OFF);
    }
}

void UiDashboardView_setTimer(
    uint8_t timerIndex,
    const ModelTimerSnapshot &timer
) {
    if (timerIndex >= 2) return;
    timerSnapshots[timerIndex] = timer;
    if (cachedTimerMode[timerIndex] != (int8_t)timer.mode ||
        cachedTimerRunning[timerIndex] != (int8_t)timer.running ||
        cachedTimerExpired[timerIndex] != (int8_t)timer.expired) {
        cachedTimerMode[timerIndex] = (int8_t)timer.mode;
        cachedTimerRunning[timerIndex] = (int8_t)timer.running;
        cachedTimerExpired[timerIndex] = (int8_t)timer.expired;
    }
    refreshDataCard(0);
    refreshDataCard(1);
}

void UiDashboardView_setTelemetry(
    const TelemetryState &telemetry,
    const char *packetRateText
) {
    telemetrySnapshot = telemetry;
    char text[24];
    if (telemetry.online) {
        snprintf(text, sizeof(text), "%d dBm", telemetry.rssi);
        setLabelTextIfChanged(
            ui.rssiLabel,
            cachedRssiText,
            sizeof(cachedRssiText),
            text
        );
        snprintf(text, sizeof(text), "LQ %u%%", telemetry.lq);
        setLabelTextIfChanged(
            ui.lqLabel,
            cachedLqText,
            sizeof(cachedLqText),
            text
        );
        if (telemetry.txPowerMw > 0) {
            snprintf(text, sizeof(text), "%umW", telemetry.txPowerMw);
        } else {
            snprintf(text, sizeof(text), "--mW");
        }
        setLabelTextIfChanged(
            ui.txPowerLabel,
            cachedTxPowerText,
            sizeof(cachedTxPowerText),
            text
        );
    } else {
        setLabelTextIfChanged(
            ui.rssiLabel,
            cachedRssiText,
            sizeof(cachedRssiText),
            "NO LINK"
        );
        setLabelTextIfChanged(
            ui.lqLabel,
            cachedLqText,
            sizeof(cachedLqText),
            "LQ --%"
        );
        setLabelTextIfChanged(
            ui.txPowerLabel,
            cachedTxPowerText,
            sizeof(cachedTxPowerText),
            "--mW"
        );
    }
    setLabelTextIfChanged(
        ui.packetRateLabel,
        cachedPacketRateText,
        sizeof(cachedPacketRateText),
        !telemetry.online || packetRateText == nullptr ||
            packetRateText[0] == '\0'
            ? "--"
            : packetRateText
    );

    int8_t signalBars = telemetry.online ? telemetry.lq / 20 : 0;
    if (signalBars > 5) signalBars = 5;
    if (signalBars != cachedSignalBars) {
        cachedSignalBars = signalBars;
        UiDashboardLayout_setSignal(ui, telemetry.lq, telemetry.online);
    }

    if (telemetry.online && telemetry.receiverBatteryValid) {
        snprintf(
            text,
            sizeof(text),
            "%.1fV",
            telemetry.receiverVoltageMv / 1000.0f
        );
        setLabelTextIfChanged(
            ui.rxVoltageLabel,
            cachedRxVoltageText,
            sizeof(cachedRxVoltageText),
            text
        );
    } else {
        setLabelTextIfChanged(
            ui.rxVoltageLabel,
            cachedRxVoltageText,
            sizeof(cachedRxVoltageText),
            "--.-V"
        );
    }
    const int16_t rxPercent = telemetry.online &&
            telemetry.receiverBatteryValid
        ? telemetry.receiverRemainingPercent
        : 0;
    if (ui.rxBatteryBar != nullptr && rxPercent != cachedRxBatteryPercent) {
        cachedRxBatteryPercent = rxPercent;
        lv_bar_set_value(ui.rxBatteryBar, rxPercent, LV_ANIM_OFF);
    }
    refreshDataCard(0);
    refreshDataCard(1);
}

void UiDashboardView_setChannelConfiguration(const ModelConfig &model) {
    uint16_t mask = 0;
    for (uint8_t channel = 0;
         channel < UI_DASHBOARD_CHANNEL_COUNT;
         channel++) {
        if (ModelSignalProcessor_configuresChannel(model, channel)) {
            mask |= (uint16_t)(1U << channel);
        }
    }
    if (configuredChannelMaskKnown && mask == configuredChannelMask) return;
    configuredChannelMask = mask;
    configuredChannelMaskKnown = true;
    for (uint8_t channel = 0;
         channel < UI_DASHBOARD_CHANNEL_COUNT;
         channel++) {
        UiDashboardLayout_setChannelConfigured(
            ui,
            channel,
            (mask & (uint16_t)(1U << channel)) != 0
        );
    }
}

void UiDashboardView_setChannels(const uint16_t *channels, size_t count) {
    if (channels == nullptr) return;
    const size_t available = count < UI_DASHBOARD_CHANNEL_COUNT
        ? count
        : UI_DASHBOARD_CHANNEL_COUNT;
    for (size_t channel = 0; channel < available; channel++) {
        if (ui.channelBars[channel] == nullptr) continue;
        const uint16_t meter =
            ChannelValueUtils_toPositionMeter(channels[channel]);
        const int16_t pixel = (int16_t)(
            ((uint32_t)meter * DASHBOARD_CHANNEL_BAR_STEPS + 1000U) /
            2000U
        );
        if (cachedChannelPixels[channel] == pixel) continue;
        cachedChannelPixels[channel] = pixel;
        lv_bar_set_value(
            ui.channelBars[channel],
            meter,
            LV_ANIM_OFF
        );
    }
}

void UiDashboardView_applyTheme(UiThemeMode mode, UiAccentColor accent) {
    UiDashboardLayout_applyTheme(ui, mode, accent);
    UiDashboardLayout_applyFocus(ui, currentFocus);
}
