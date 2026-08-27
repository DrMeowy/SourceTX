#ifndef UI_TELEMETRY_OVERVIEW_VIEW_H
#define UI_TELEMETRY_OVERVIEW_VIEW_H

#include <lvgl.h>

#include "Types.h"
#include "GpsLapTimer.h"

static constexpr int UI_TELEMETRY_ACTION_SESSION_LOG = 9800;
static constexpr int UI_TELEMETRY_ACTION_RESET_SESSION = 9801;
static constexpr int UI_TELEMETRY_ACTION_LINK_SETTINGS = 9802;
static constexpr int UI_TELEMETRY_ACTION_RX_POWER = 9803;
static constexpr int UI_TELEMETRY_ACTION_SPEED_RUN = 9804;
static constexpr int UI_TELEMETRY_ACTION_RESET_SPEED_RUN = 9805;
static constexpr int UI_TELEMETRY_ACTION_RUN_HISTORY = 9806;
static constexpr int UI_TELEMETRY_ACTION_LAP_TIMER = 9807;
static constexpr int UI_TELEMETRY_ACTION_SPEED_RUN_TAB = 9808;
static constexpr int UI_TELEMETRY_ACTION_SET_LAP_GATE = 9809;
static constexpr int UI_TELEMETRY_ACTION_RESET_LAPS = 9810;

struct TelemetrySessionSnapshot;

typedef void (*UiTelemetryOverviewView_ActivateFn)(int action);

void UiTelemetryOverviewView_begin(lv_obj_t *parent);
void UiTelemetryOverviewView_setActivateCallback(
    UiTelemetryOverviewView_ActivateFn callback
);
void UiTelemetryOverviewView_show(const TelemetryState &telemetry);
void UiTelemetryOverviewView_showSession(
    const TelemetrySessionSnapshot &session
);
void UiTelemetryOverviewView_showSpeedRun(
    const TelemetryState &telemetry,
    const TelemetrySessionSnapshot &session
);
void UiTelemetryOverviewView_showLapTimer(
    const GpsLapTimerSnapshot &snapshot
);
bool UiTelemetryOverviewView_isShowingSession();
bool UiTelemetryOverviewView_isShowingSpeedRun();
bool UiTelemetryOverviewView_isShowingLapTimer();
bool UiTelemetryOverviewView_isVisible();
void UiTelemetryOverviewView_hide();
void UiTelemetryOverviewView_release();

#endif
