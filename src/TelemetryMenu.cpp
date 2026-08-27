#include "TelemetryMenu.h"

#include "BatterySafety.h"
#include "ModelManager.h"
#include "RxPowerEditor.h"
#include "SharedState.h"
#include "TelemetryHistoryMenu.h"
#include "GpsLapTimer.h"
#include "TelemetryRunHistory.h"
#include "TelemetrySessionLogger.h"
#include "TelemetryUnits.h"
#include "UiGlobalActions.h"
#include "UiManager.h"
#include "UiMenuView.h"
#include "UiTelemetryOverviewView.h"
#include "TelemetrySensorsView.h"

namespace {

TelemetryMenu_NavigateFn navigateFn = nullptr;
TelemetryMenu_RedrawFn redrawFn = nullptr;
bool resetConfirmationVisible = false;
bool resetFailureVisible = false;
enum ConfirmationAction : uint8_t {
    CONFIRM_NONE = 0,
    CONFIRM_RESET_SESSION,
    CONFIRM_RESET_SPEED_RUN,
    CONFIRM_SET_LAP_GATE,
    CONFIRM_RESET_LAPS
};
ConfirmationAction confirmationAction = CONFIRM_NONE;
TransmitterSettings workingLinkSettings;
bool linkSettingsDirty = false;
int selectedLinkRow = 0;
int selectedSensorRow = 0;
int selectedAlarmRow = 0;
uint8_t editAlarmRow = 0;

constexpr int LINK_ROW_COUNT = 3;
constexpr int UI_LINK_WARNINGS_BASE = 9820;
constexpr int UI_LINK_LQ_BASE = 9840;
constexpr int UI_LINK_LOSS_BASE = 9860;
constexpr uint8_t LINK_LQ_OPTIONS[] = {10, 15, 20, 25, 30, 40, 50};
constexpr uint16_t LINK_LOSS_OPTIONS[] = {500, 1000, 1500, 2000, 3000, 5000};

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

void showSession() {
    const TelemetrySessionSnapshot session = TelemetrySessionLogger_snapshot();
    UiManager_showTelemetrySession(session);
}

int closestLqOption(uint8_t value) {
    int best = 0;
    int bestDistance = 255;
    for (int index = 0;
         index < (int)(sizeof(LINK_LQ_OPTIONS) / sizeof(LINK_LQ_OPTIONS[0]));
         index++) {
        const int distance = abs((int)LINK_LQ_OPTIONS[index] - (int)value);
        if (distance < bestDistance) {
            best = index;
            bestDistance = distance;
        }
    }
    return best;
}

int closestLossOption(uint16_t value) {
    int best = 0;
    int bestDistance = 10000;
    for (int index = 0;
         index < (int)(sizeof(LINK_LOSS_OPTIONS) /
             sizeof(LINK_LOSS_OPTIONS[0]));
         index++) {
        const int distance = abs((int)LINK_LOSS_OPTIONS[index] - (int)value);
        if (distance < bestDistance) {
            best = index;
            bestDistance = distance;
        }
    }
    return best;
}

void showLinkSettings() {
    static const char *const items[LINK_ROW_COUNT] = {
        "LINK WARNINGS",
        "LQ WARNING",
        "LINK LOSS DELAY"
    };
    const UiInlineDropdownSpec dropdowns[LINK_ROW_COUNT] = {
        {
            0,
            "OFF\nON",
            workingLinkSettings.telemetryAlarmsEnabled ? 1 : 0,
            UI_LINK_WARNINGS_BASE,
            120
        },
        {
            1,
            "10%\n15%\n20%\n25%\n30%\n40%\n50%",
            closestLqOption(workingLinkSettings.telemetryLqWarningPercent),
            UI_LINK_LQ_BASE,
            130
        },
        {
            2,
            "0.5 sec\n1.0 sec\n1.5 sec\n2.0 sec\n3.0 sec\n5.0 sec",
            closestLossOption(workingLinkSettings.telemetryLossDelayMs),
            UI_LINK_LOSS_BASE,
            140
        }
    };
    UiManager_showMenuListWithDropdowns(
        "LINK ALERTS",
        "TELEMETRY SAFETY",
        items,
        LINK_ROW_COUNT,
        selectedLinkRow,
        "",
        dropdowns,
        LINK_ROW_COUNT
    );
}

void showSpeedRun() {
    TelemetryState telemetry;
    SharedState_getTelemetry(telemetry, 0);
    const TelemetrySessionSnapshot session = TelemetrySessionLogger_snapshot();
    UiManager_showTelemetrySpeedRun(telemetry, session);
}

void showLapTimer() {
    UiManager_showTelemetryLapTimer(GpsLapTimer_snapshot());
}

void openLinkSettings() {
    workingLinkSettings = BatterySafety_settings();
    linkSettingsDirty = false;
    selectedLinkRow = 0;
    navigate(SCREEN_TELEMETRY_LINK_SETTINGS);
}

bool saveLinkSettings() {
    if (!linkSettingsDirty) return true;
    if (!ModelManager_saveTransmitterSettings(workingLinkSettings)) {
        UiManager_showRuntimeToast(
            "SAVE FAILED",
            "LINK SETTINGS REMAIN UNSAVED"
        );
        return false;
    }
    BatterySafety_configure(workingLinkSettings);
    linkSettingsDirty = false;
    return true;
}

void activateLinkRow(int row) {
    selectedLinkRow = constrain(row, 0, LINK_ROW_COUNT - 1);
    UiMenuView_openDropdownForItem(selectedLinkRow);
}

void requestReset(bool speedRun) {
    confirmationAction = speedRun
        ? CONFIRM_RESET_SPEED_RUN
        : CONFIRM_RESET_SESSION;
    resetConfirmationVisible = true;
    UiManager_showConfirmation(
        speedRun ? "RESET SPEED RUN" : "RESET SESSION LOG",
        speedRun
            ? "SAVE THIS GPS RUN TO HISTORY, THEN RESET\n"
              "SPEED, DISTANCE AND ACCELERATION TIMES?"
            : "SAVE THIS RUN TO HISTORY, THEN RESET\n"
              "DURATION, SPEED, DISTANCE AND LINK RECORDS?",
        "RESET",
        true,
        true
    );
}

void requestSetLapGate() {
    confirmationAction = CONFIRM_NONE;
    TelemetryState telemetry;
    SharedState_getTelemetry(telemetry, 0);
    if (!GpsLapTimer_canSetGate(telemetry)) {
        resetFailureVisible = true;
        char message[112];
        snprintf(
            message,
            sizeof(message),
            "DRIVE THROUGH THE START LINE AT %.1f %s OR FASTER\n"
            "WITH A FRESH GPS FIX AND AT LEAST 4 SATELLITES.",
            TelemetryUnits::speed(30),
            TelemetryUnits::speedUnit());
        UiManager_showConfirmation(
            "GATE NOT READY",
            message,
            "OK",
            false,
            true
        );
        return;
    }
    confirmationAction = CONFIRM_SET_LAP_GATE;
    resetConfirmationVisible = true;
    UiManager_showConfirmation(
        "SET START / FINISH",
        "SAVE THIS POSITION AND TRAVEL DIRECTION AS THE\n"
        "VIRTUAL LAP GATE FOR THE ACTIVE MODEL?",
        "SET GATE",
        false,
        true
    );
}

void requestResetLaps() {
    confirmationAction = CONFIRM_RESET_LAPS;
    resetConfirmationVisible = true;
    UiManager_showConfirmation(
        "RESET LAP SESSION",
        "CLEAR CURRENT, LAST AND BEST LAP TIMES?\n"
        "THE SAVED START / FINISH GATE WILL BE KEPT.",
        "RESET",
        true,
        true
    );
}

void dismissReset() {
    resetConfirmationVisible = false;
    confirmationAction = CONFIRM_NONE;
    UiManager_hideConfirmation();
}

void dismissResetFailure() {
    resetFailureVisible = false;
    UiManager_hideConfirmation();
}

void showActionFailure(const char *title, const char *message) {
    resetConfirmationVisible = false;
    confirmationAction = CONFIRM_NONE;
    resetFailureVisible = true;
    UiManager_showConfirmation(title, message, "OK", false, true);
}

void confirmAction() {
    if (confirmationAction == CONFIRM_SET_LAP_GATE) {
        TelemetryState telemetry;
        SharedState_getTelemetry(telemetry, 0);
        if (!GpsLapTimer_setGate(telemetry)) {
            showActionFailure(
                "GATE NOT SAVED",
                "THE GPS FIX CHANGED OR STORAGE VERIFICATION FAILED.\n"
                "DRIVE THROUGH THE LINE AND TRY AGAIN."
            );
            return;
        }
        dismissReset();
        redraw();
        return;
    }
    if (confirmationAction == CONFIRM_RESET_LAPS) {
        GpsLapTimer_resetLaps();
        dismissReset();
        redraw();
        return;
    }

    const TelemetrySessionSnapshot session = TelemetrySessionLogger_snapshot();
    const bool hasSession = session.sampleCount > 0 ||
        session.durationSeconds > 0 || session.maximumSpeedDeciKph > 0;
    if (hasSession && !TelemetryRunHistory_archive(session)) {
        showActionFailure(
            "RUN NOT RESET",
            "THE RUN COULD NOT BE SAVED. CURRENT DATA WAS RETAINED."
        );
        return;
    }
    TelemetrySessionLogger_reset();
    dismissReset();
    redraw();
}

}  // namespace

void TelemetryMenu_begin(
    TelemetryMenu_NavigateFn navigateCallback,
    TelemetryMenu_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
    TelemetryHistoryMenu_begin(navigateCallback, redrawCallback);
}

void TelemetryMenu_open() {
    resetConfirmationVisible = false;
    resetFailureVisible = false;
    confirmationAction = CONFIRM_NONE;
    linkSettingsDirty = false;
    navigate(SCREEN_TELEMETRY);
}

void TelemetryMenu_openSensors() {
    selectedSensorRow = 0;
    navigate(SCREEN_TELEMETRY_SENSORS);
}

void TelemetryMenu_openAlarms() {
    selectedAlarmRow = 0;
    navigate(SCREEN_TELEMETRY_ALARMS);
}

void TelemetryMenu_openSpeedRun() {
    navigate(SCREEN_TELEMETRY_SPEED_RUN);
}

void TelemetryMenu_openLapTimer() {
    navigate(SCREEN_TELEMETRY_LAP_TIMER);
}

void adjustAlarm(int row, int direction) {
    (void)direction;
    TransmitterSettings settings;
    if (!ModelManager_loadTransmitterSettings(settings)) {
        settings = ModelManager_createDefaultTransmitterSettings();
    }
    TelemetryThresholdSettings &t = settings.telemetryThresholds;
    if (row == 0) t.temperatureEnabled = !t.temperatureEnabled;
    else if (row == 1) t.currentEnabled = !t.currentEnabled;
    else if (row == 2) t.capacityEnabled = !t.capacityEnabled;
    else if (row == 3) t.rpmEnabled = !t.rpmEnabled;
    else if (row == 4) t.speedEnabled = !t.speedEnabled;
    else if (row == 5) {
        settings.telemetryLqWarningPercent = (uint8_t)constrain(
            (int)settings.telemetryLqWarningPercent + direction * 5, 5, 50);
    }
    if (!ModelManager_saveTransmitterSettings(settings)) {
        UiManager_showRuntimeToast("SAVE FAILED", "ALARM SETTING NOT SAVED");
    }
    redraw();
}

void adjustAlarmValue(uint8_t row, int direction) {
    TransmitterSettings settings;
    if (!ModelManager_loadTransmitterSettings(settings)) {
        settings = ModelManager_createDefaultTransmitterSettings();
    }
    TelemetryThresholdSettings &t = settings.telemetryThresholds;
    if (row == 0) {
        t.maximumTemperatureC = (int16_t)constrain(
            (int)t.maximumTemperatureC + direction, 40, 130);
    } else if (row == 1) {
        t.maximumCurrentDeciA = (uint16_t)constrain(
            (int)t.maximumCurrentDeciA + direction * 50, 100, 3000);
    } else if (row == 2) {
        t.maximumCapacityMah = (uint16_t)constrain(
            (int)t.maximumCapacityMah + direction * 100, 500, 10000);
    } else if (row == 3) {
        t.maximumRpmHundreds = (uint16_t)constrain(
            (int)t.maximumRpmHundreds + direction * 10, 10, 800);
    } else if (row == 4) {
        t.maximumSpeedDeciKph = (uint16_t)constrain(
            (int)t.maximumSpeedDeciKph + direction * 50, 100, 2500);
    } else if (row == 5) {
        settings.telemetryLqWarningPercent = (uint8_t)constrain(
            (int)settings.telemetryLqWarningPercent + direction * 5, 5, 50);
    }
    if (!ModelManager_saveTransmitterSettings(settings)) {
        UiManager_showRuntimeToast("SAVE FAILED", "ALARM VALUE NOT SAVED");
    }
    redraw();
}

bool TelemetryMenu_ownsScreen(UiScreen screen) {
    return screen == SCREEN_TELEMETRY ||
        screen == SCREEN_TELEMETRY_LOG ||
        screen == SCREEN_TELEMETRY_LINK_SETTINGS ||
        screen == SCREEN_TELEMETRY_SPEED_RUN ||
        screen == SCREEN_TELEMETRY_LAP_TIMER ||
        screen == SCREEN_TELEMETRY_SENSORS ||
        screen == SCREEN_TELEMETRY_ALARMS ||
        screen == SCREEN_TELEMETRY_ALARM_VALUE ||
        TelemetryHistoryMenu_ownsScreen(screen);
}

void TelemetryMenu_render(UiScreen screen) {
    if (screen == SCREEN_TELEMETRY) {
        TelemetryState telemetry;
        SharedState_getTelemetry(telemetry, 0);
        UiManager_showTelemetryOverview(telemetry);
    } else if (screen == SCREEN_TELEMETRY_LOG) showSession();
    else if (screen == SCREEN_TELEMETRY_LINK_SETTINGS) showLinkSettings();
    else if (screen == SCREEN_TELEMETRY_SPEED_RUN) showSpeedRun();
    else if (screen == SCREEN_TELEMETRY_LAP_TIMER) showLapTimer();
    else if (screen == SCREEN_TELEMETRY_SENSORS) {
        TelemetryState telemetry;
        SharedState_getTelemetry(telemetry, 0);
        TelemetrySensorsView_showSensors(telemetry, selectedSensorRow);
    } else if (screen == SCREEN_TELEMETRY_ALARMS) {
        TransmitterSettings settings;
        if (!ModelManager_loadTransmitterSettings(settings)) {
            settings = ModelManager_createDefaultTransmitterSettings();
        }
        TelemetrySensorsView_showAlarms(settings, selectedAlarmRow);
    } else if (screen == SCREEN_TELEMETRY_ALARM_VALUE) {
        TransmitterSettings settings;
        if (!ModelManager_loadTransmitterSettings(settings)) {
            settings = ModelManager_createDefaultTransmitterSettings();
        }
        TelemetrySensorsView_showAlarmValue(settings, editAlarmRow);
    } else if (TelemetryHistoryMenu_ownsScreen(screen)) {
        TelemetryHistoryMenu_render();
    }
}

void TelemetryMenu_handleBack(UiScreen screen) {
    if (TelemetryHistoryMenu_ownsScreen(screen)) {
        TelemetryHistoryMenu_handleBack();
        return;
    }
    if (resetFailureVisible) {
        dismissResetFailure();
        return;
    }
    if (resetConfirmationVisible) {
        dismissReset();
        return;
    }
    if (screen == SCREEN_TELEMETRY_ALARM_VALUE) {
        navigate(SCREEN_TELEMETRY_ALARMS);
        return;
    }
    if (screen == SCREEN_TELEMETRY_SENSORS || screen == SCREEN_TELEMETRY_ALARMS) {
        navigate(SCREEN_SETTINGS_RECEIVER);
        return;
    }
    if (screen == SCREEN_TELEMETRY_LINK_SETTINGS && !saveLinkSettings()) return;
    navigate(screen == SCREEN_TELEMETRY
        ? SCREEN_SETTINGS_RECEIVER
        : SCREEN_TELEMETRY);
}

void TelemetryMenu_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (TelemetryHistoryMenu_ownsScreen(screen)) {
        TelemetryHistoryMenu_handleInput(left, right, up, down, mid);
        return;
    }
    if (resetFailureVisible) {
        if (left || mid) dismissResetFailure();
        return;
    }
    if (resetConfirmationVisible) {
        if (left) dismissReset();
        else if (mid) confirmAction();
        return;
    }
    if (left) {
        TelemetryMenu_handleBack(screen);
        return;
    }
    if (screen == SCREEN_TELEMETRY_SENSORS) {
        if (up) selectedSensorRow = (selectedSensorRow <= 0) ? 7 : selectedSensorRow - 1;
        else if (down) selectedSensorRow = (selectedSensorRow >= 7) ? 0 : selectedSensorRow + 1;
        redraw();
        return;
    }
    if (screen == SCREEN_TELEMETRY_ALARMS) {
        if (up) selectedAlarmRow = (selectedAlarmRow <= 0) ? 5 : selectedAlarmRow - 1;
        else if (down) selectedAlarmRow = (selectedAlarmRow >= 5) ? 0 : selectedAlarmRow + 1;
        else if (right && selectedAlarmRow < 5) {
            adjustAlarm(selectedAlarmRow, 1);
        } else if (mid || right) {
            editAlarmRow = (uint8_t)selectedAlarmRow;
            navigate(SCREEN_TELEMETRY_ALARM_VALUE);
        }
        redraw();
        return;
    }
    if (screen == SCREEN_TELEMETRY_ALARM_VALUE) {
        if (up || right) adjustAlarmValue(editAlarmRow, 1);
        else if (down) adjustAlarmValue(editAlarmRow, -1);
        else if (mid) navigate(SCREEN_TELEMETRY_ALARMS);
        return;
    }
    if (screen == SCREEN_TELEMETRY_LINK_SETTINGS) {
        if (up) {
            selectedLinkRow = selectedLinkRow <= 0
                ? LINK_ROW_COUNT - 1
                : selectedLinkRow - 1;
            redraw();
        } else if (down) {
            selectedLinkRow = selectedLinkRow >= LINK_ROW_COUNT - 1
                ? 0
                : selectedLinkRow + 1;
            redraw();
        } else if (mid || right) activateLinkRow(selectedLinkRow);
    } else if (screen == SCREEN_TELEMETRY && (mid || right)) {
        navigate(SCREEN_TELEMETRY_LOG);
    } else if (screen == SCREEN_TELEMETRY_LOG) {
        if (right) TelemetryHistoryMenu_open(screen);
        else if (mid) requestReset(false);
    } else if (screen == SCREEN_TELEMETRY_SPEED_RUN) {
        if (right) TelemetryHistoryMenu_open(screen);
        else if (up || down) navigate(SCREEN_TELEMETRY_LAP_TIMER);
        else if (mid) requestReset(true);
    } else if (screen == SCREEN_TELEMETRY_LAP_TIMER) {
        if (up || down || right) navigate(SCREEN_TELEMETRY_SPEED_RUN);
        else if (mid) requestSetLapGate();
    }
}

void TelemetryMenu_handleTouch(UiScreen screen, int itemOrAction) {
    if (TelemetryHistoryMenu_ownsScreen(screen)) {
        TelemetryHistoryMenu_handleTouch(itemOrAction);
        return;
    }
    if (resetFailureVisible) {
        if (
            itemOrAction == UI_GLOBAL_ACTION_DIALOG_CONFIRM ||
            itemOrAction == UI_GLOBAL_ACTION_DIALOG_CANCEL
        ) dismissResetFailure();
        return;
    }
    if (resetConfirmationVisible) {
        if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CONFIRM) confirmAction();
        else if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CANCEL) dismissReset();
        return;
    }
    if (itemOrAction == UI_GLOBAL_ACTION_SAVE) {
        TelemetryMenu_handleBack(screen);
    } else if (
        screen == SCREEN_TELEMETRY_LINK_SETTINGS &&
        itemOrAction >= 0 && itemOrAction < LINK_ROW_COUNT
    ) {
        activateLinkRow(itemOrAction);
    } else if (
        screen == SCREEN_TELEMETRY_LINK_SETTINGS &&
        itemOrAction >= UI_LINK_WARNINGS_BASE &&
        itemOrAction < UI_LINK_WARNINGS_BASE + 2
    ) {
        workingLinkSettings.telemetryAlarmsEnabled =
            itemOrAction - UI_LINK_WARNINGS_BASE == 1;
        linkSettingsDirty = true;
        redraw();
    } else if (
        screen == SCREEN_TELEMETRY_LINK_SETTINGS &&
        itemOrAction >= UI_LINK_LQ_BASE &&
        itemOrAction < UI_LINK_LQ_BASE +
            (int)(sizeof(LINK_LQ_OPTIONS) / sizeof(LINK_LQ_OPTIONS[0]))
    ) {
        workingLinkSettings.telemetryLqWarningPercent =
            LINK_LQ_OPTIONS[itemOrAction - UI_LINK_LQ_BASE];
        linkSettingsDirty = true;
        redraw();
    } else if (
        screen == SCREEN_TELEMETRY_LINK_SETTINGS &&
        itemOrAction >= UI_LINK_LOSS_BASE &&
        itemOrAction < UI_LINK_LOSS_BASE +
            (int)(sizeof(LINK_LOSS_OPTIONS) / sizeof(LINK_LOSS_OPTIONS[0]))
    ) {
        workingLinkSettings.telemetryLossDelayMs =
            LINK_LOSS_OPTIONS[itemOrAction - UI_LINK_LOSS_BASE];
        linkSettingsDirty = true;
        redraw();
    } else if (screen == SCREEN_TELEMETRY &&
        itemOrAction == UI_TELEMETRY_ACTION_SESSION_LOG) {
        navigate(SCREEN_TELEMETRY_LOG);
    } else if (screen == SCREEN_TELEMETRY &&
        itemOrAction == UI_TELEMETRY_ACTION_LINK_SETTINGS) {
        openLinkSettings();
    } else if (screen == SCREEN_TELEMETRY &&
        itemOrAction == UI_TELEMETRY_ACTION_RX_POWER) {
        RxPowerEditor_openRxFrom(SCREEN_TELEMETRY);
    } else if (screen == SCREEN_TELEMETRY &&
        itemOrAction == UI_TELEMETRY_ACTION_SPEED_RUN) {
        navigate(SCREEN_TELEMETRY_SPEED_RUN);
    } else if (screen == SCREEN_TELEMETRY_LOG &&
        itemOrAction == UI_TELEMETRY_ACTION_RESET_SESSION) {
        requestReset(false);
    } else if (screen == SCREEN_TELEMETRY_SPEED_RUN &&
        itemOrAction == UI_TELEMETRY_ACTION_RESET_SPEED_RUN) {
        requestReset(true);
    } else if (screen == SCREEN_TELEMETRY_SPEED_RUN &&
        itemOrAction == UI_TELEMETRY_ACTION_LAP_TIMER) {
        navigate(SCREEN_TELEMETRY_LAP_TIMER);
    } else if (screen == SCREEN_TELEMETRY_LAP_TIMER &&
        itemOrAction == UI_TELEMETRY_ACTION_SPEED_RUN_TAB) {
        navigate(SCREEN_TELEMETRY_SPEED_RUN);
    } else if (screen == SCREEN_TELEMETRY_LAP_TIMER &&
        itemOrAction == UI_TELEMETRY_ACTION_SET_LAP_GATE) {
        requestSetLapGate();
    } else if (screen == SCREEN_TELEMETRY_LAP_TIMER &&
        itemOrAction == UI_TELEMETRY_ACTION_RESET_LAPS) {
        requestResetLaps();
    } else if (
        (screen == SCREEN_TELEMETRY_LOG ||
            screen == SCREEN_TELEMETRY_SPEED_RUN) &&
        itemOrAction == UI_TELEMETRY_ACTION_RUN_HISTORY
    ) {
        TelemetryHistoryMenu_open(screen);
    } else if (
        screen == SCREEN_TELEMETRY_ALARMS &&
        itemOrAction >= UI_TELEMETRY_ALARM_ENABLE_BASE &&
        itemOrAction < UI_TELEMETRY_ALARM_ENABLE_BASE + 10
    ) {
        const int offset = itemOrAction - UI_TELEMETRY_ALARM_ENABLE_BASE;
        const int row = offset / 2;
        TransmitterSettings settings;
        if (!ModelManager_loadTransmitterSettings(settings)) {
            settings = ModelManager_createDefaultTransmitterSettings();
        }
        const bool enabled = (offset & 1) != 0;
        TelemetryThresholdSettings &thresholds = settings.telemetryThresholds;
        if (row == 0) thresholds.temperatureEnabled = enabled;
        else if (row == 1) thresholds.currentEnabled = enabled;
        else if (row == 2) thresholds.capacityEnabled = enabled;
        else if (row == 3) thresholds.rpmEnabled = enabled;
        else if (row == 4) thresholds.speedEnabled = enabled;
        if (!ModelManager_saveTransmitterSettings(settings)) {
            UiManager_showRuntimeToast("SAVE FAILED", "ALARM SETTING NOT SAVED");
        }
        selectedAlarmRow = row;
        redraw();
    } else if (screen == SCREEN_TELEMETRY_ALARMS && itemOrAction >= 0 && itemOrAction <= 5) {
        editAlarmRow = (uint8_t)itemOrAction;
        navigate(SCREEN_TELEMETRY_ALARM_VALUE);
    } else if (screen == SCREEN_TELEMETRY_ALARM_VALUE) {
        if (itemOrAction == UI_VALUE_ACTION_DECREMENT) {
            adjustAlarmValue(editAlarmRow, -1);
        } else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) {
            adjustAlarmValue(editAlarmRow, 1);
        } else if (itemOrAction == UI_VALUE_ACTION_SAVE) {
            navigate(SCREEN_TELEMETRY_ALARMS);
        }
    }
}

void TelemetryMenu_handleFocus(UiScreen screen, int itemIndex) {
    if (TelemetryHistoryMenu_ownsScreen(screen)) {
        TelemetryHistoryMenu_handleFocus(itemIndex);
        return;
    }
    if (
        screen == SCREEN_TELEMETRY_LINK_SETTINGS &&
        itemIndex >= 0 && itemIndex < LINK_ROW_COUNT
    ) {
        selectedLinkRow = itemIndex;
    }
}
