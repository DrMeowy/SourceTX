#ifndef UI_DASHBOARD_VIEW_H
#define UI_DASHBOARD_VIEW_H

#include <Arduino.h>
#include <lvgl.h>

#include "ModelTimer.h"
#include "Types.h"

typedef void (*UiDashboardView_ActivateFn)(int action);
typedef void (*UiDashboardView_FocusFn)(int action);

void UiDashboardView_begin(lv_obj_t *parent);
void UiDashboardView_setActivateCallback(UiDashboardView_ActivateFn callback);
void UiDashboardView_setFocusCallback(UiDashboardView_FocusFn callback);
void UiDashboardView_show();
void UiDashboardView_hide();
bool UiDashboardView_isVisible();
void UiDashboardView_release();

void UiDashboardView_setFocus(DashboardFocus focus);
void UiDashboardView_setConfiguration(const DashboardConfig &configuration);
void UiDashboardView_setModel(
    uint8_t modelIndex,
    const char *modelName,
    const char *vehicleDescription,
    ModelImageId imageId
);
void UiDashboardView_setClock(const char *timeText, const char *dateText);
void UiDashboardView_setTxBattery(float voltage, uint8_t percent, bool valid);
void UiDashboardView_setTimer(uint8_t timerIndex, const ModelTimerSnapshot &timer);
void UiDashboardView_applyTheme(UiThemeMode mode, UiAccentColor accent);
void UiDashboardView_setTelemetry(
    const TelemetryState &telemetry,
    const char *packetRateText
);
void UiDashboardView_setChannelConfiguration(const ModelConfig &model);
void UiDashboardView_setChannels(const uint16_t *channels, size_t count);

#endif
