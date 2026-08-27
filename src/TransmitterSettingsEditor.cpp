#include "TransmitterSettingsEditor.h"

#include <stdio.h>

#include "BatterySafety.h"
#include "CrashReport.h"
#include "DeveloperMode.h"
#include "DebugPerformanceMonitor.h"
#include "ModelManager.h"
#include "TransmitterSettingsView.h"
#include "AlertCenter.h"
#include "DashboardClock.h"
#include "UiGlobalActions.h"
#include "UiAboutView.h"
#include "UiManager.h"
#include "FirmwareUpdateEditor.h"
#include "SourceTxWifiCredentials.h"
#include "TelemetryRunHistory.h"
#include "GpsLapTimer.h"
#include "TransmitterMenuIds.h"
#include "ReceiverMatchController.h"
#include "SystemDiagnostics.h"
#include "SettingsDomains.h"
#include "ModelTransferManager.h"

namespace {

TransmitterSettingsEditor_NavigateFn navigateFn = nullptr;
TransmitterSettingsEditor_RedrawFn redrawFn = nullptr;
TransmitterSettings working;
int selected = 0;
int lastListIndex = 0;
int developerReturnIndex = 0;
uint8_t aboutLogoTapCount = 0;
uint32_t lastAboutLogoTapMs = 0;

constexpr int DEVELOPER_ITEM_CRASH_REPORT = 0;
constexpr int DEVELOPER_ITEM_DIAGNOSTICS = 1;
constexpr int DEVELOPER_ITEM_PERFORMANCE = 2;
constexpr int DEVELOPER_ITEM_ALERT_HISTORY = 3;
constexpr int DEVELOPER_ITEM_RESET_LOGS = 4;
constexpr int DEVELOPER_ITEM_COUNT = 5;
char performanceItem[40] = "Performance Overlay  OFF";
const char *developerItems[DEVELOPER_ITEM_COUNT] = {
    "Crash Report", "Diagnostics", performanceItem, "Alert History",
    "Reset Logs"
};
bool logResetConfirmationVisible = false;
bool factoryResetReturnsToAbout = true;

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

void loadWorking() {
    working = BatterySafety_settings();
}

void openFactoryResetConfirmation() {
    factoryResetReturnsToAbout = true;
    selected = 1;
    navigate(SCREEN_TX_FACTORY_RESET_CONFIRM);
}

void activateAboutAction() {
    if (selected == 0) {
        FirmwareUpdateEditor_openFromAbout();
    } else {
        openFactoryResetConfirmation();
    }
}

void toggleExperimentalAutoModelMatch() {
    const bool previous = working.experimentalAutoModelMatch;
    working.experimentalAutoModelMatch = !previous;
    if (!ModelManager_saveTransmitterSettings(working)) {
        working.experimentalAutoModelMatch = previous;
        UiManager_showRuntimeToast(
            "SAVE FAILED",
            "AUTO MODEL MATCH WAS NOT CHANGED"
        );
        redraw();
        return;
    }
    BatterySafety_configure(working);
    ReceiverMatchController_setEnabled(working.experimentalAutoModelMatch);
    UiManager_showRuntimeToast(
        "AUTO MODEL MATCH",
        working.experimentalAutoModelMatch ? "ENABLED" : "DISABLED"
    );
    redraw();
}

void handleAboutLogoTap() {
    const uint32_t now = millis();
    if (lastAboutLogoTapMs == 0 || now - lastAboutLogoTapMs > 1200U) {
        aboutLogoTapCount = 0;
    }
    lastAboutLogoTapMs = now;
    if (++aboutLogoTapCount < 3) return;
    aboutLogoTapCount = 0;
    if (DeveloperMode_enable()) {
        SettingsDomains_refresh();
        UiManager_showRuntimeToast(
            "DEVELOPER OPTIONS", "UNLOCKED IN TOOLS");
    } else {
        UiManager_showRuntimeToast("DEVELOPER OPTIONS", "STORAGE ERROR");
    }
}

void showDeveloperOptions() {
    snprintf(
        performanceItem,
        sizeof(performanceItem),
        "Performance Overlay  %s",
        DebugPerformanceMonitor_isEnabled() ? "ON" : "OFF"
    );
    UiManager_showMenuList(
        "DEVELOPER OPTIONS",
        "ENGINEERING TOOLS",
        developerItems,
        DEVELOPER_ITEM_COUNT,
        selected,
        ""
    );
}

void showExperimentalSettings() {
    static char autoMatchItem[48];
    snprintf(
        autoMatchItem,
        sizeof(autoMatchItem),
        "AUTO MODEL MATCH  %s",
        working.experimentalAutoModelMatch ? "ON" : "OFF"
    );
    const char *items[] = {autoMatchItem};
    UiManager_showMenuList(
        "EXPERIMENTAL",
        "OPTIONAL FEATURES",
        items,
        1,
        selected,
        "OFF BY DEFAULT / CONFIRM MODEL BEFORE OUTPUT"
    );
}

void openLogResetConfirmation() {
    logResetConfirmationVisible = true;
    UiManager_showConfirmation(
        "RESET LOGS",
        "CLEAR CRASH REPORTS, RESET COUNTERS AND ALERT HISTORY?\n"
        "MODELS AND SETTINGS WILL NOT BE CHANGED.",
        "RESET",
        true,
        true
    );
}

void performLogReset() {
    const bool cleared = SystemDiagnostics_clearLogs();
    logResetConfirmationVisible = false;
    UiManager_hideConfirmation();
    UiManager_showRuntimeToast(
        cleared ? "LOGS RESET" : "RESET INCOMPLETE",
        cleared
            ? "DIAGNOSTIC HISTORY CLEARED"
            : "A PERSISTENT LOG COULD NOT BE CLEARED"
    );
    redraw();
}

void activateDeveloperItem() {
    developerReturnIndex = selected;
    if (selected == DEVELOPER_ITEM_CRASH_REPORT) {
        navigate(SCREEN_TX_CRASH_REPORT);
    } else if (selected == DEVELOPER_ITEM_DIAGNOSTICS) {
        navigate(SCREEN_TX_DIAGNOSTICS);
    } else if (selected == DEVELOPER_ITEM_PERFORMANCE) {
        DebugPerformanceMonitor_toggle();
        redraw();
    } else if (selected == DEVELOPER_ITEM_ALERT_HISTORY) {
        selected = 0;
        navigate(SCREEN_TX_ALERT_HISTORY);
    } else if (selected == DEVELOPER_ITEM_RESET_LOGS) {
        openLogResetConfirmation();
    }
}

void performFactoryReset() {
    UiManager_showPage(
        "FACTORY RESET",
        "#FF6673 FACTORY RESET#\nRESETTING RADIO STORAGE...\n#718099 PLEASE WAIT#"
    );
    lv_timer_handler();
    lv_refr_now(nullptr);
    const bool modelStorageReset = ModelManager_factoryReset();
    const bool wifiCredentialsReset = SourceTxWifiCredentials_clear();
    const bool runHistoryReset = TelemetryRunHistory_clear();
    const bool lapGatesReset = GpsLapTimer_clearAllStoredGates();
    const bool clockReset = DashboardClock_clear();
    const bool favoritesReset = SettingsDomains_clearFavorites();
    const bool modelBackupReset = ModelTransferManager_clearStoredBackup();
    const bool developerStateReset = DeveloperMode_clear();
    const bool diagnosticLogsReset = SystemDiagnostics_clearLogs();
    if (
        modelStorageReset && wifiCredentialsReset && runHistoryReset &&
        lapGatesReset && clockReset && favoritesReset && modelBackupReset &&
        developerStateReset && diagnosticLogsReset
    ) {
        delay(120);
        ESP.restart();
        return;
    }
    navigate(factoryResetReturnsToAbout
        ? SCREEN_TX_ABOUT
        : SCREEN_SETTINGS_SYSTEM);
}

}  // namespace

void TransmitterSettingsEditor_begin(
    TransmitterSettingsEditor_NavigateFn navigateCallback,
    TransmitterSettingsEditor_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

bool TransmitterSettingsEditor_ownsScreen(UiScreen screen) {
    return
        screen == SCREEN_TX_DEVELOPER_OPTIONS ||
        screen == SCREEN_TX_EXPERIMENTAL_SETTINGS ||
        screen == SCREEN_TX_DIAGNOSTICS ||
        screen == SCREEN_TX_CRASH_REPORT ||
        screen == SCREEN_TX_ALERT_HISTORY ||
        screen == SCREEN_TX_ABOUT ||
        screen == SCREEN_TX_FACTORY_RESET_CONFIRM;
}

bool TransmitterSettingsEditor_openFromList(int itemIndex) {
    UiScreen destination;
    if (itemIndex == TX_MENU_ABOUT) destination = SCREEN_TX_ABOUT;
    else if (itemIndex == TX_MENU_DEVELOPER && DeveloperMode_isEnabled()) {
        destination = SCREEN_TX_DEVELOPER_OPTIONS;
    }
    else if (itemIndex == TX_MENU_EXPERIMENTAL) {
        destination = SCREEN_TX_EXPERIMENTAL_SETTINGS;
    }
    else return false;
    lastListIndex = itemIndex;
    selected = 0;
    logResetConfirmationVisible = false;
    if (destination == SCREEN_TX_EXPERIMENTAL_SETTINGS) loadWorking();
    if (destination == SCREEN_TX_ABOUT) {
        aboutLogoTapCount = 0;
        lastAboutLogoTapMs = 0;
    }
    navigate(destination);
    return true;
}

void TransmitterSettingsEditor_openFactoryResetFromSettings() {
    factoryResetReturnsToAbout = false;
    selected = 1;
    navigate(SCREEN_TX_FACTORY_RESET_CONFIRM);
}

int TransmitterSettingsEditor_lastListIndex() {
    return lastListIndex;
}

void TransmitterSettingsEditor_render(UiScreen screen) {
    if (screen == SCREEN_TX_DEVELOPER_OPTIONS) {
        showDeveloperOptions();
    } else if (screen == SCREEN_TX_EXPERIMENTAL_SETTINGS) {
        showExperimentalSettings();
    } else if (screen == SCREEN_TX_DIAGNOSTICS) {
        TransmitterSettingsView_showDiagnostics();
    } else if (screen == SCREEN_TX_CRASH_REPORT) {
        TransmitterSettingsView_showCrashReport();
    } else if (screen == SCREEN_TX_ALERT_HISTORY) {
        TransmitterSettingsView_showAlertHistory(selected);
    } else if (screen == SCREEN_TX_ABOUT) {
        UiManager_showAbout(selected);
    } else if (screen == SCREEN_TX_FACTORY_RESET_CONFIRM) {
        UiManager_showAbout(1);
        UiManager_showConfirmation(
            "FACTORY RESET",
            "ARE YOU SURE YOU WANT TO RESET?\n"
            "ALL SETTINGS AND CONFIGURATIONS WILL BE ERASED.",
            "RESET",
            true,
            true
        );
    }
}

void TransmitterSettingsEditor_handleBack(UiScreen screen) {
    if (screen == SCREEN_TX_DEVELOPER_OPTIONS &&
        logResetConfirmationVisible) {
        logResetConfirmationVisible = false;
        UiManager_hideConfirmation();
        redraw();
        return;
    }
    if (screen == SCREEN_TX_FACTORY_RESET_CONFIRM) {
        UiManager_hideConfirmation();
        navigate(factoryResetReturnsToAbout
            ? SCREEN_TX_ABOUT
            : SCREEN_SETTINGS_SYSTEM);
    } else if (
        screen == SCREEN_TX_DIAGNOSTICS ||
        screen == SCREEN_TX_CRASH_REPORT ||
        screen == SCREEN_TX_ALERT_HISTORY
    ) {
        selected = developerReturnIndex;
        navigate(SCREEN_TX_DEVELOPER_OPTIONS);
    } else if (screen == SCREEN_TX_EXPERIMENTAL_SETTINGS) {
        navigate(SCREEN_SETTINGS_TOOLS);
    } else {
        navigate(SCREEN_SETTINGS_TRANSMITTER);
    }
}

void TransmitterSettingsEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (left) {
        TransmitterSettingsEditor_handleBack(screen);
        return;
    }
    if (screen == SCREEN_TX_DEVELOPER_OPTIONS) {
        if (logResetConfirmationVisible) {
            if (mid || right) performLogReset();
            return;
        }
        if (up) selected = selected <= 0
            ? DEVELOPER_ITEM_COUNT - 1 : selected - 1;
        else if (down) selected = selected >= DEVELOPER_ITEM_COUNT - 1
            ? 0 : selected + 1;
        if (up || down) redraw();
        else if (mid || right) activateDeveloperItem();
        return;
    }
    if (screen == SCREEN_TX_EXPERIMENTAL_SETTINGS) {
        if (up || down || mid || right) {
            toggleExperimentalAutoModelMatch();
        }
        return;
    }
    if (screen == SCREEN_TX_ALERT_HISTORY) {
        const int historyCount = AlertCenter_historyCount();
        const int count = historyCount == 0 ? 1 : historyCount + 1;
        if (up) selected = selected <= 0 ? count - 1 : selected - 1;
        else if (down) selected = selected >= count - 1 ? 0 : selected + 1;
        if (up || down) redraw();
        else if ((mid || right) && historyCount > 0 && selected == historyCount) {
            AlertCenter_clearResolvedHistory();
            selected = 0;
            redraw();
        }
        return;
    }
    if (screen == SCREEN_TX_ABOUT) {
        if (up || down) selected = selected == 0 ? 1 : 0;
        if (up || down) redraw();
        else if (mid || right) activateAboutAction();
        return;
    }
    if (screen == SCREEN_TX_FACTORY_RESET_CONFIRM) {
        if (mid || right) performFactoryReset();
        return;
    }
}

void TransmitterSettingsEditor_handleTouch(
    UiScreen screen,
    int itemOrAction
) {
    if (screen == SCREEN_TX_DEVELOPER_OPTIONS &&
        logResetConfirmationVisible) {
        if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CONFIRM) {
            performLogReset();
        } else if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CANCEL) {
            logResetConfirmationVisible = false;
            UiManager_hideConfirmation();
            redraw();
        }
        return;
    }
    if (screen == SCREEN_TX_ABOUT) {
        if (itemOrAction == UI_ABOUT_ACTION_DEVELOPER_TAP) {
            handleAboutLogoTap();
            return;
        }
        if (itemOrAction >= 0 && itemOrAction < 2) {
            selected = itemOrAction;
            activateAboutAction();
        }
        return;
    }
    if (screen == SCREEN_TX_DEVELOPER_OPTIONS && itemOrAction >= 0 &&
        itemOrAction < DEVELOPER_ITEM_COUNT) {
        selected = itemOrAction;
        activateDeveloperItem();
        return;
    }
    if (screen == SCREEN_TX_EXPERIMENTAL_SETTINGS && itemOrAction == 0) {
        toggleExperimentalAutoModelMatch();
        return;
    }
    if (screen == SCREEN_TX_FACTORY_RESET_CONFIRM) {
        if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CONFIRM) {
            performFactoryReset();
        } else if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CANCEL) {
            UiManager_hideConfirmation();
            navigate(factoryResetReturnsToAbout
                ? SCREEN_TX_ABOUT
                : SCREEN_SETTINGS_SYSTEM);
        }
        return;
    }
    if (screen == SCREEN_TX_ALERT_HISTORY && itemOrAction >= 0) {
        const int historyCount = AlertCenter_historyCount();
        if (historyCount > 0 && itemOrAction == historyCount) {
            AlertCenter_clearResolvedHistory();
            selected = 0;
            redraw();
        }
    }
}

void TransmitterSettingsEditor_handleFocus(UiScreen screen, int itemIndex) {
    int count = 0;
    if (screen == SCREEN_TX_DEVELOPER_OPTIONS) {
        count = DEVELOPER_ITEM_COUNT;
    }
    else if (screen == SCREEN_TX_EXPERIMENTAL_SETTINGS) count = 1;
    else if (screen == SCREEN_TX_ALERT_HISTORY) {
        const int historyCount = AlertCenter_historyCount();
        count = historyCount == 0 ? 1 : historyCount + 1;
    } else if (screen == SCREEN_TX_ABOUT) count = 2;
    if (itemIndex >= 0 && itemIndex < count) selected = itemIndex;
}
