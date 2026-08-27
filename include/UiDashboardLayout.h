#ifndef UI_DASHBOARD_LAYOUT_H
#define UI_DASHBOARD_LAYOUT_H

#include <lvgl.h>

#include "Types.h"

constexpr int UI_DASHBOARD_CHANNEL_COUNT = 12;

struct UiDashboardLayoutObjects {
    lv_obj_t *root = nullptr;
    lv_obj_t *mainContent = nullptr;
    lv_obj_t *touchHost = nullptr;
    lv_obj_t *modelCard = nullptr;
    lv_obj_t *batteryCard = nullptr;
    lv_obj_t *txCard = nullptr;
    lv_obj_t *channelMonitorCard = nullptr;
    lv_obj_t *timerCards[2] = {nullptr};
    lv_obj_t *settingsButton = nullptr;
    lv_obj_t *clockButton = nullptr;
    lv_obj_t *quickButtons[4] = {nullptr};
    lv_obj_t *quickTouchAreas[4] = {nullptr};
    lv_obj_t *modelLabel = nullptr;
    lv_obj_t *modelImage = nullptr;
    lv_obj_t *vehicleDescriptionLabel = nullptr;
    lv_obj_t *headerModelLabel = nullptr;
    lv_obj_t *headerBatteryLabel = nullptr;
    lv_obj_t *timeLabel = nullptr;
    lv_obj_t *dateLabel = nullptr;
    lv_obj_t *txVoltageLabel = nullptr;
    lv_obj_t *rxVoltageLabel = nullptr;
    lv_obj_t *rssiLabel = nullptr;
    lv_obj_t *lqLabel = nullptr;
    lv_obj_t *packetRateLabel = nullptr;
    lv_obj_t *txPowerLabel = nullptr;
    lv_obj_t *dataTitleLabels[2] = {nullptr};
    lv_obj_t *dataValueLabels[2] = {nullptr};
    lv_obj_t *dataStateLabels[2] = {nullptr};
    lv_obj_t *dataTouchAreas[2] = {nullptr};
    lv_obj_t *quickLabels[4] = {nullptr};
    lv_obj_t *txBatteryBar = nullptr;
    lv_obj_t *rxBatteryBar = nullptr;
    lv_obj_t *signalBars[5] = {nullptr};
    lv_obj_t *channelBars[UI_DASHBOARD_CHANNEL_COUNT] = {nullptr};
};

void UiDashboardLayout_build(
    lv_obj_t *parent,
    UiDashboardLayoutObjects &objects,
    lv_event_cb_t actionHandler,
    lv_event_cb_t channelSwipeHandler
);
void UiDashboardLayout_setVisible(lv_obj_t *object, bool visible);
void UiDashboardLayout_applyFocus(
    UiDashboardLayoutObjects &objects,
    DashboardFocus focus
);
void UiDashboardLayout_applyTimerFocus(
    UiDashboardLayoutObjects &objects,
    uint8_t timerIndex
);
void UiDashboardLayout_setSignal(
    UiDashboardLayoutObjects &objects,
    uint8_t linkQuality,
    bool online
);
void UiDashboardLayout_setChannelConfigured(
    UiDashboardLayoutObjects &objects,
    uint8_t channel,
    bool configured
);
void UiDashboardLayout_setTimerState(
    UiDashboardLayoutObjects &objects,
    uint8_t timerIndex,
    ModelTimerMode mode,
    bool running,
    bool expired
);
void UiDashboardLayout_setDataCard(
    UiDashboardLayoutObjects &objects,
    uint8_t index,
    const char *title,
    const char *value,
    const char *state
);
void UiDashboardLayout_setQuickLabel(
    UiDashboardLayoutObjects &objects,
    uint8_t index,
    const char *label
);
void UiDashboardLayout_applyTheme(
    UiDashboardLayoutObjects &objects,
    UiThemeMode mode,
    UiAccentColor accent
);

#endif
