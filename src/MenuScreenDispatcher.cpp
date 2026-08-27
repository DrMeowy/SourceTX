#include "MenuScreenDispatcher.h"

#include <stdio.h>

#include "AdvancedSettingsEditor.h"
#include "BasicSettingsEditor.h"
#include "CrsfDeviceMenu.h"
#include "DeveloperMode.h"
#include "DashboardSettingsEditor.h"
#include "DashboardLayoutStore.h"
#include "DashboardLayoutValidation.h"
#include "ModelMenu.h"
#include "ModelTimerEditor.h"
#include "ModelTransferManager.h"
#include "ProfessionalControlsEditor.h"
#include "ReceiverFailsafeSync.h"
#include "RxPowerEditor.h"
#include "SettingsDomains.h"
#include "SettingsLabels.h"
#include "StartupPreflight.h"
#include "SharedState.h"
#include "SurfaceSetupEditor.h"
#include "SystemSettingsEditor.h"
#include "FirmwareUpdateEditor.h"
#include "FeedbackSettingsEditor.h"
#include "TelemetryMenu.h"
#include "TelemetrySettingsEditor.h"
#include "TransmitterMenuIds.h"
#include "TransmitterSettingsEditor.h"
#include "UiManager.h"

int MenuScreenDispatcher_itemCount(UiScreen screen) {
    if (screen == SCREEN_SETTINGS_ROOT) {
        return SettingsDomains_categoryCount();
    }
    const int domain = SettingsDomains_forScreen(screen);
    return domain >= 0
        ? SettingsDomains_itemCount((SettingsDomain)domain)
        : 0;
}

void MenuScreenDispatcher_show(
    UiScreen &screen,
    DashboardFocus dashboardFocus,
    BottomNavItem bottomNav,
    int selectedIndex,
    uint8_t channelMonitorBank,
    bool settingsCategoryFocused
) {
    if (RxPowerEditor_ownsScreen(screen)) {
        RxPowerEditor_render(screen);
        return;
    }
    if (DashboardSettingsEditor_ownsScreen(screen)) {
        DashboardSettingsEditor_render(screen);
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
    if (TelemetrySettingsEditor_ownsScreen(screen)) {
        TelemetrySettingsEditor_render(screen);
        return;
    }
    if (ProfessionalControlsEditor_ownsScreen(screen)) {
        ProfessionalControlsEditor_render(screen);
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
    if (FeedbackSettingsEditor_ownsScreen(screen)) {
        FeedbackSettingsEditor_render(screen);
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
    if (ModelTransferManager_ownsScreen(screen)) {
        ModelTransferManager_render();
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
            {
                ModelConfig model;
                uint8_t modelIndex = 1;
                DashboardLayoutSchema1 layout;
                const bool useCustom =
                    SharedState_getActiveModel(model, modelIndex, 0) &&
                    model.dashboard.activeDashboard !=
                        DASHBOARD_CLASSIC_PAGE_INDEX &&
                    DashboardLayoutStore_load(layout) &&
                    DashboardLayout_isPageEnabled(
                        layout, model.dashboard.activeDashboard);
                if (useCustom) {
                    UiManager_showCustomDashboard(
                        layout,
                        model.dashboard.activeDashboard,
                        model.name,
                        model.vehicleDescription,
                        model.imageId,
                        modelIndex
                    );
                } else {
                    UiManager_showDashboard();
                }
            }
            UiManager_setDashboardFocus(dashboardFocus);
            UiManager_updateBottomDock(bottomNav);
            return;
        case SCREEN_MODEL_SELECT:
        case SCREEN_MODEL_RENAME:
        case SCREEN_MODEL_DESCRIPTION:
        case SCREEN_MODEL_TEMPLATE:
        case SCREEN_MODEL_CONFIRM:
            ModelMenu_render(screen);
            return;
        case SCREEN_SETTINGS_ROOT:
            UiManager_showSettingsDrawer(
                SettingsDomains_categories(),
                SettingsDomains_categoryCount(),
                selectedIndex
            );
            return;
        case SCREEN_SETTINGS_MODEL:
        case SCREEN_SETTINGS_LINK:
        case SCREEN_SETTINGS_RADIO:
        case SCREEN_SETTINGS_SYSTEM:
        case SCREEN_SETTINGS_TOOLS: {
            const SettingsDomain domain = (SettingsDomain)
                SettingsDomains_forScreen(screen);
            UiManager_showSettingsWorkspace(
                SettingsDomains_title(domain),
                SettingsDomains_categories(),
                SettingsDomains_categoryCount(),
                domain,
                SettingsDomains_items(domain),
                SettingsDomains_itemCount(domain),
                selectedIndex,
                settingsCategoryFocused
            );
            return;
        }
        case SCREEN_CHANNEL_MONITOR:
            UiManager_showChannelMonitor(channelMonitorBank);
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
