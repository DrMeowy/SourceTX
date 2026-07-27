#include "MenuScreenDispatcher.h"

#include <stdio.h>

#include "AdvancedSettingsEditor.h"
#include "BasicSettingsEditor.h"
#include "CrsfDeviceMenu.h"
#include "DateTimeEditor.h"
#include "ModelMenu.h"
#include "ModelTimerEditor.h"
#include "ReceiverFailsafeSync.h"
#include "SettingsLabels.h"
#include "SharedState.h"
#include "StartupPreflight.h"
#include "SurfaceSetupEditor.h"
#include "SystemSettingsEditor.h"
#include "FirmwareUpdateEditor.h"
#include "TelemetryMenu.h"
#include "TransmitterSettingsEditor.h"
#include "UiManager.h"

namespace {

const char *const settingsRootItems[] = {
    SettingsLabels::BASIC,
    SettingsLabels::ADVANCED,
    SettingsLabels::TRANSMITTER,
    SettingsLabels::RECEIVER
};

const char *const basicItems[] = {
    "Reverse", "End Points", "Trims", "DR / Expo", "Channel Map",
    "Dead Zone", "Calibration"
};

const char *const advancedItems[] = {
    "Throttle Curve", "Throttle Hold", "Steering Speed", "Brake ABS",
    "Failsafe", "Mixes", "Drive Profiles", "4WS Steering"
};

const char *const transmitterItems[] = {
    "System Settings", "Timer Settings", "Switch Settings", "Boot Settings",
    "Theme Settings", "Alarm Settings", "Vibration Settings",
    "Battery Settings", "Display Settings", "Diagnostics", "Alert History",
    "About", "Date & Time"
};

const char *const receiverItems[] = {
    "Input Monitor", "Channel Monitor", "Servo View", "Output Test Check",
    "Telemetry", "ELRS Module"
};

template <size_t Size>
constexpr int countOf(const char *const (&)[Size]) {
    return (int)Size;
}

void showElrs() {
    TelemetryState telemetry;
    SharedState_getTelemetry(telemetry, 0);

    char text[384];
    if (telemetry.online) {
        snprintf(
            text,
            sizeof(text),
            "#F29CA3 EXPRESSLRS / LIVE#\n"
            "#F4F7FB RSSI  %d dBm#\n"
            "#F4F7FB LINK  %u%%#\n"
            "#F4F7FB POWER %u mW  RF MODE %u#\n"
            "#F4F7FB RX BAT %.1fV  USED %lumAh#\n"
            "#718099 250Hz  |  TELEMETRY AUTO\nLEFT BACK#",
            telemetry.rssi,
            telemetry.lq,
            telemetry.txPowerMw,
            telemetry.rfMode,
            telemetry.receiverVoltageMv / 1000.0f,
            (unsigned long)telemetry.receiverCapacityMah
        );
    } else {
        snprintf(
            text,
            sizeof(text),
            "#F29CA3 EXPRESSLRS / LINK#\n"
            "#FF6673 NO TELEMETRY#\n"
            "#F4F7FB HANDSET OUTPUT ACTIVE#\n"
            "#718099 250Hz  |  WAITING FOR RX\nLEFT BACK#"
        );
    }
    UiManager_showPage("EXPRESSLRS", text);
}

}  // namespace

int MenuScreenDispatcher_itemCount(UiScreen screen) {
    switch (screen) {
        case SCREEN_SETTINGS_ROOT: return countOf(settingsRootItems);
        case SCREEN_SETTINGS_BASIC: return countOf(basicItems);
        case SCREEN_SETTINGS_ADVANCED: return countOf(advancedItems);
        case SCREEN_SETTINGS_TRANSMITTER: return countOf(transmitterItems);
        case SCREEN_SETTINGS_RECEIVER: return countOf(receiverItems);
        default: return 0;
    }
}

void MenuScreenDispatcher_refreshElrs() {
    showElrs();
}

void MenuScreenDispatcher_show(
    UiScreen &screen,
    DashboardFocus dashboardFocus,
    BottomNavItem bottomNav,
    int selectedIndex,
    uint8_t channelMonitorBank,
    bool settingsCategoryFocused
) {
    if (DateTimeEditor_ownsScreen(screen)) {
        DateTimeEditor_render(screen);
        return;
    }
    if (ReceiverFailsafeSync_ownsScreen(screen)) {
        ReceiverFailsafeSync_render();
        return;
    }
    if (TelemetryMenu_ownsScreen(screen)) {
        TelemetryMenu_render(screen);
        return;
    }
    if (CrsfDeviceMenu_ownsScreen(screen)) {
        CrsfDeviceMenu_render(screen);
        return;
    }
    if (AdvancedSettingsEditor_ownsScreen(screen)) {
        AdvancedSettingsEditor_render(screen);
        return;
    }
    if (SurfaceSetupEditor_ownsScreen(screen)) {
        SurfaceSetupEditor_render(screen);
        return;
    }
    if (TransmitterSettingsEditor_ownsScreen(screen)) {
        TransmitterSettingsEditor_render(screen);
        return;
    }
    if (FirmwareUpdateEditor_ownsScreen(screen)) {
        FirmwareUpdateEditor_render(screen);
        return;
    }
    if (SystemSettingsEditor_ownsScreen(screen)) {
        SystemSettingsEditor_render(screen);
        return;
    }
    if (ModelTimerEditor_ownsScreen(screen)) {
        ModelTimerEditor_render(screen);
        return;
    }

    switch (screen) {
        case SCREEN_BOOT_SPLASH:
            UiManager_showBootSplash();
            return;
        case SCREEN_STARTUP_PREFLIGHT:
            UiManager_showStartupPreflight(StartupPreflight_snapshot());
            return;
        case SCREEN_DASHBOARD:
            UiManager_showDashboard();
            UiManager_setDashboardFocus(dashboardFocus);
            UiManager_updateBottomDock(bottomNav);
            return;
        case SCREEN_MODEL_SELECT:
        case SCREEN_MODEL_ACTIONS:
        case SCREEN_MODEL_RENAME:
        case SCREEN_MODEL_DESCRIPTION:
        case SCREEN_MODEL_IMAGE_SELECT:
        case SCREEN_MODEL_TEMPLATE:
        case SCREEN_MODEL_CONFIRM:
            ModelMenu_render(screen);
            return;
        case SCREEN_ELRS:
            showElrs();
            return;
        case SCREEN_SETTINGS_ROOT:
            UiManager_showSettingsDrawer(
                settingsRootItems,
                countOf(settingsRootItems),
                selectedIndex
            );
            return;
        case SCREEN_SETTINGS_BASIC:
            UiManager_showSettingsWorkspace(
                SettingsLabels::BASIC,
                settingsRootItems,
                countOf(settingsRootItems),
                0,
                basicItems,
                countOf(basicItems),
                selectedIndex,
                settingsCategoryFocused
            );
            return;
        case SCREEN_SETTINGS_ADVANCED:
            UiManager_showSettingsWorkspace(
                SettingsLabels::ADVANCED,
                settingsRootItems,
                countOf(settingsRootItems),
                1,
                advancedItems,
                countOf(advancedItems),
                selectedIndex,
                settingsCategoryFocused
            );
            return;
        case SCREEN_SETTINGS_TRANSMITTER:
            UiManager_showSettingsWorkspace(
                SettingsLabels::TRANSMITTER,
                settingsRootItems,
                countOf(settingsRootItems),
                2,
                transmitterItems,
                countOf(transmitterItems),
                selectedIndex,
                settingsCategoryFocused
            );
            return;
        case SCREEN_SETTINGS_RECEIVER:
            UiManager_showSettingsWorkspace(
                SettingsLabels::RECEIVER,
                settingsRootItems,
                countOf(settingsRootItems),
                3,
                receiverItems,
                countOf(receiverItems),
                selectedIndex,
                settingsCategoryFocused
            );
            return;
        case SCREEN_CHANNEL_MONITOR:
            UiManager_showChannelMonitor(channelMonitorBank);
            return;
        case SCREEN_INPUT_MONITOR:
            UiManager_showInputMonitor();
            return;
        case SCREEN_SERVO_VIEW:
            UiManager_showServoView();
            return;
        case SCREEN_OUTPUT_TEST_SAFETY_CHECK:
            UiManager_showOutputTestSafetyCheck();
            return;
        default:
            if (BasicSettingsEditor_ownsScreen(screen)) {
                BasicSettingsEditor_render(screen);
                return;
            }
            screen = SCREEN_DASHBOARD;
            UiManager_showDashboard();
            return;
    }
}
