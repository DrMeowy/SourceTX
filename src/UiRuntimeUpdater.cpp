#include "UiRuntimeUpdater.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "AlertCenter.h"
#include "BatterySafety.h"
#include "Config.h"
#include "CrsfDeviceManager.h"
#include "CrsfPacketRateLabel.h"
#include "DashboardClock.h"
#include "DashboardDataSourceRuntime.h"
#include "DashboardWidgetRuntime.h"
#include "ModelImageCatalog.h"
#include "RuntimeControlManager.h"
#include "RxBatteryCalibration.h"
#include "SharedState.h"
#include "UiBootSplashView.h"
#include "UiChannelMonitorView.h"
#include "UiDashboardView.h"
#include "UiNotificationView.h"
#include "UiRuntimeToastView.h"
#include "UiServoView.h"

namespace {

static unsigned long lastUiRefreshMs = 0;
static unsigned long lastBatteryRefreshMs = 0;
static unsigned long lastClockRefreshMs = 0;
static unsigned long lastPacketRateRefreshMs = 0;
static char dashboardPacketRate[16] = "--";
static bool dashboardPacketRateFromParameter = false;

static char lastHeaderBatteryText[32] = "";

static const char *batterySymbol(uint8_t percent) {
    if (percent >= 85) return LV_SYMBOL_BATTERY_FULL;
    if (percent >= 65) return LV_SYMBOL_BATTERY_3;
    if (percent >= 40) return LV_SYMBOL_BATTERY_2;
    if (percent >= 15) return LV_SYMBOL_BATTERY_1;
    return LV_SYMBOL_BATTERY_EMPTY;
}

static void updateBatteryUi(lv_obj_t *voltLbl) {
    if (voltLbl == nullptr) return;

    const BatterySafetySnapshot battery = BatterySafety_snapshot();

    char vbuf[32];

    if (!battery.sensorOk) {
        snprintf(vbuf, sizeof(vbuf), "%s --.-V", LV_SYMBOL_BATTERY_EMPTY);
    } else {
        snprintf(
            vbuf,
            sizeof(vbuf),
            "%s %.1fV",
            batterySymbol(battery.percent),
            battery.voltage
        );
    }

    if (strncmp(lastHeaderBatteryText, vbuf, sizeof(lastHeaderBatteryText)) != 0) {
        snprintf(
            lastHeaderBatteryText,
            sizeof(lastHeaderBatteryText),
            "%s",
            vbuf
        );
        lv_label_set_text(voltLbl, lastHeaderBatteryText);
    }
    if (UiDashboardView_isVisible()) {
        UiDashboardView_setTxBattery(
            battery.voltage,
            battery.percent,
            battery.sensorOk
        );
    }
}

static void updateDashboardClock() {
    if (!UiDashboardView_isVisible()) return;
    char timeText[16];
    char dateText[20];
    DashboardClock_format(
        timeText,
        sizeof(timeText),
        dateText,
        sizeof(dateText)
    );
    UiDashboardView_setClock(timeText, dateText);
}

static void updatePacketRateCache(unsigned long now) {
    if (now - lastPacketRateRefreshMs < 1000UL) return;
    lastPacketRateRefreshMs = now;
    for (uint8_t id = 1; id <= CRSF_PARAMETER_CACHE_MAX; id++) {
        CrsfParameterSnapshot parameter;
        if (!CrsfDeviceManager_getParameter(id, parameter)) continue;
        if (strcmp(parameter.name, "Packet Rate") != 0) continue;
        if (parameter.valueText[0] != '\0') {
            if (!CrsfPacketRateLabel_normalize(
                    parameter.valueText,
                    dashboardPacketRate,
                    sizeof(dashboardPacketRate)
                )) continue;
        } else if (parameter.unit[0] != '\0') {
            char formatted[sizeof(dashboardPacketRate)];
            snprintf(
                formatted,
                sizeof(formatted),
                "%ld%s",
                (long)parameter.value,
                parameter.unit
            );
            if (!CrsfPacketRateLabel_normalize(
                    formatted,
                    dashboardPacketRate,
                    sizeof(dashboardPacketRate)
                )) continue;
        }
        dashboardPacketRateFromParameter = true;
        return;
    }
}

static void updateTelemetryUi() {
    if (!UiDashboardView_isVisible()) return;
    TelemetryState telemetry;
    if (!SharedState_getTelemetry(telemetry, 0)) {
        return;
    }

    if (telemetry.online) {
        updatePacketRateCache(millis());
        if (!dashboardPacketRateFromParameter) {
            CrsfPacketRateLabel_fromRfMode(
                telemetry.rfMode,
                dashboardPacketRate,
                sizeof(dashboardPacketRate)
            );
        }
    }
    TelemetryState displayed = telemetry;
    ModelConfig model;
    uint8_t modelIndex = 1;
    if (
        displayed.receiverBatteryValid &&
        SharedState_getActiveModel(model, modelIndex, 0)
    ) {
        displayed.receiverVoltageMv =
            RxBatteryCalibration::correctedMillivolts(
                displayed.receiverVoltageMv,
                model.rxBattery
            );
        if (model.rxBattery.cellCount != RX_BATTERY_CELLS_AUTO) {
            displayed.receiverRemainingPercent =
                RxBatteryCalibration::estimatedPercent(
                    displayed.receiverVoltageMv,
                    model.rxBattery
                );
        }
    }
    UiDashboardView_setTelemetry(displayed, dashboardPacketRate);
}

static void updateChannelBars() {
    const bool dashboardVisible = UiDashboardView_isVisible();
    const bool monitorVisible = UiChannelMonitorView_isVisible();
    const bool servoVisible = UiServoView_isVisible();
    if (!dashboardVisible && !monitorVisible && !servoVisible) {
        return;
    }

    RcChannelState rc;

    if (!SharedState_getRcSnapshot(rc, 0)) {
        return;
    }

    ModelConfig model;
    RadioControlSettings inputMap;
    uint8_t modelIndex = 1;
    const bool modelAvailable =
        (dashboardVisible || servoVisible) &&
        SharedState_getActiveModel(model, modelIndex, 0);
    const bool inputMapAvailable =
        !servoVisible ||
        SharedState_getRadioControlSettings(inputMap, pdMS_TO_TICKS(2));

    if (dashboardVisible) {
        UiDashboardView_setChannels(rc.channels, CRSF_CHANNEL_COUNT);
        if (modelAvailable) {
            UiDashboardView_setChannelConfiguration(model);
        }
    }

    if (monitorVisible) {
        UiChannelMonitorView_update(rc.channels, CRSF_CHANNEL_COUNT);
    }

    if (servoVisible && modelAvailable && inputMapAvailable) {
        UiServoView_update(model, inputMap, rc);
    }
}

static void updateWidgetDashboard() {
    if (!DashboardWidgetRuntime_isVisible()) return;
    ModelConfig model;
    uint8_t modelIndex = 1;
    if (!SharedState_getActiveModel(model, modelIndex, 0)) return;
    DashboardDataContext context;
    DashboardDataSourceRuntime_capture(context);
    char timeText[16];
    char dateText[20];
    DashboardClock_format(
        timeText, sizeof(timeText), dateText, sizeof(dateText));
    DashboardWidgetRuntimeSnapshot snapshot;
    snapshot.data = &context;
    snapshot.modelName = model.name;
    snapshot.modelDescription = model.vehicleDescription;
    snapshot.modelImage = ModelImageCatalog_image(model.imageId);
    snapshot.modelIndex = modelIndex;
    snapshot.timeText = timeText;
    snapshot.dateText = dateText;
    DashboardWidgetRuntime_update(snapshot);
}

}  // namespace

void UiRuntimeUpdater_update(lv_obj_t *scr, lv_obj_t *voltLbl) {
    unsigned long now = millis();

    SystemMode mode = SharedState_getSystemMode();

    if (now - lastUiRefreshMs >= UI_REFRESH_PERIOD_MS) {
        lastUiRefreshMs = now;

        if (mode == SYSTEM_MODE_TX) {
            updateTelemetryUi();
            updateChannelBars();
            updateWidgetDashboard();
        }
    }

    if (now - lastBatteryRefreshMs >= BATTERY_REFRESH_MS) {
        lastBatteryRefreshMs = now;
        updateBatteryUi(voltLbl);
    }

    if (now - lastClockRefreshMs >= 1000UL) {
        lastClockRefreshMs = now;
        updateDashboardClock();
    }

    AlertSnapshot alert = AlertCenter_current();
    // Allow the short branding animation to complete cleanly. Any queued boot
    // faults appear immediately after the dashboard is revealed.
    if (UiBootSplashView_isVisible()) alert.visible = false;
    if (alert.visible) UiNotificationView_begin(scr);
    UiNotificationView_update(alert);

    static uint32_t lastRuntimeNoticeSequence = 0;
    const RuntimeControlNotice notice = RuntimeControlManager_notice();
    if (notice.sequence != lastRuntimeNoticeSequence) {
        if (!alert.visible) {
            lastRuntimeNoticeSequence = notice.sequence;
            UiRuntimeToastView_show(notice.title, notice.detail);
        }
    }
    if (alert.visible) UiRuntimeToastView_hide();
    else UiRuntimeToastView_update();
}
