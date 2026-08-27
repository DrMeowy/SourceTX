#include "MenuManager.h"

#include <string.h>

#include "Config.h"
#include "Debug.h"
#include "Types.h"
#include "InputManager.h"
#include "UiManager.h"
#include "UiGlobalActions.h"
#include "SharedState.h"
#include "BasicSettingsEditor.h"
#include "AdvancedSettingsEditor.h"
#include "SurfaceSetupEditor.h"
#include "ProfessionalControlsEditor.h"
#include "RuntimeControlManager.h"
#include "ModelSignalProcessor.h"
#include "ModelMenu.h"
#include "ModelManager.h"
#include "ChannelValueUtils.h"
#include "ControlRouter.h"
#include "TouchControlManager.h"
#include "OutputTestSafety.h"
#include "UiOutputTestSafetyView.h"
#include "CrsfDeviceMenu.h"
#include "RuntimeSafety.h"
#include "StartupPreflight.h"
#include "UiPreflightView.h"
#include "BatterySafety.h"
#include "AlertCenter.h"
#include "UiNotificationView.h"
#include "TransmitterSettingsEditor.h"
#include "SystemSettingsEditor.h"
#include "FirmwareUpdateEditor.h"
#include "RuntimeSupervisor.h"
#include "Backlight.h"
#include "ModelTimer.h"
#include "ModelTimerEditor.h"
#include "ModelTransferManager.h"
#include "InactivityMonitor.h"
#include "TelemetryMenu.h"
#include "TelemetrySettingsEditor.h"
#include "ReceiverFailsafeSync.h"
#include "RxPowerEditor.h"
#include "FeedbackController.h"
#include "FeedbackSettingsEditor.h"
#include "MenuScreenDispatcher.h"
#include "MenuTimerUi.h"
#include "SettingsDomains.h"
#include "UiSettingsSplitView.h"
#include "TransmitterMenuIds.h"
#include "ReceiverMatchController.h"
#include "ReceiverProfileBindingStore.h"
#include "DashboardConfigUtils.h"
#include "DashboardNavigation.h"
#include "DashboardSettingsEditor.h"

static constexpr uint32_t OUTPUT_SAFETY_INPUT_REFRESH_MS = 20;
static constexpr uint32_t OUTPUT_SAFETY_VIEW_REFRESH_MS = 50;
static constexpr uint32_t TELEMETRY_LAP_REFRESH_MS = 100;
static constexpr uint32_t TELEMETRY_PAGE_REFRESH_MS = 500;
static constexpr uint32_t PREFLIGHT_VIEW_REFRESH_MS = 50;
static constexpr uint32_t DIAGNOSTICS_VIEW_REFRESH_MS = 500;
static constexpr uint32_t CALIBRATION_LIVE_REFRESH_MS = 50;
static constexpr uint32_t CHANNEL_EDITOR_LIVE_REFRESH_MS = 50;
static constexpr uint32_t MODEL_PUBLISH_TIMEOUT_MS = 20;

static ButtonState btnLeft;
static ButtonState btnRight;
static ButtonState btnUp;
static ButtonState btnDown;

static UiScreen currentScreen = SCREEN_DASHBOARD;
static DashboardFocus dashboardFocus = DASH_FOCUS_NONE;
static BottomNavItem bottomNav = BOTTOM_TELEMETRY;

static uint8_t activeModelIndex = 1;

static int selectedIndex = 0;
static uint8_t channelMonitorBank = 0;
static int outputSafetyThrottlePercent = 0;
static bool outputSafetyThrottleMapped = false;
static unsigned long lastOutputSafetyInputMs = 0;
static unsigned long lastOutputSafetyUiMs = 0;
static unsigned long bootSplashStartedMs = 0;
static uint32_t bootSplashDurationMs = DISPLAY_SPLASH_DURATION_MS;
static bool bootSplashClockStarted = false;
static bool pendingTouchEvent = false;
static int pendingTouchItemIndex = -1;
static bool pendingTestNavigation = false;
static bool pendingTestLeft = false;
static bool pendingTestRight = false;
static bool pendingTestUp = false;
static bool pendingTestDown = false;
static bool pendingTestMid = false;
static bool dashboardQuickReturn = false;
static int settingsCategory = 0;
static int settingsItemSelections[SETTINGS_DOMAIN_COUNT] = {};
static bool settingsCategoryFocused = false;
// Public settings page that opened the current feature editor.
static UiScreen featureReturnScreen = SCREEN_SETTINGS_MODEL;
static bool channelSetupPromptVisible = false;
static bool channelSetupPromptDismissed = false;

static void resetSettingsNavigationState() {
    settingsCategory = 0;
    for (int &selection : settingsItemSelections) selection = 0;
    settingsCategoryFocused = false;
    UiSettingsSplitView_resetNavigation();
}

// Return target for settings opened from model actions.
static bool modelSettingsReturnToActions = false;

enum MenuEventType {
    MENU_EVENT_NAVIGATION = 0,
    MENU_EVENT_TOUCH_ITEM,
    MENU_EVENT_BOOT_TIMEOUT,
    MENU_EVENT_PREFLIGHT_ACCEPT,
    MENU_EVENT_NOTIFICATION_ACK
};

struct MenuEvent {
    MenuEventType type = MENU_EVENT_NAVIGATION;
    int itemIndex = -1;
    bool left = false;
    bool right = false;
    bool up = false;
    bool down = false;
    bool mid = false;
};

static void transitionMenuState(const MenuEvent &event);
static void modelMenuActiveChangedCallback(uint8_t modelIndex);
static void handlePageNavigation(
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);

static UiScreen screenForSettingsCategory(int category) {
    if (category < 0 || category >= SETTINGS_DOMAIN_COUNT) {
        return SCREEN_SETTINGS_MODEL;
    }
    return SettingsDomains_screen((SettingsDomain)category);
}

static bool isLegacySettingsDestination(UiScreen screen) {
    return screen == SCREEN_SETTINGS_BASIC ||
        screen == SCREEN_SETTINGS_ADVANCED ||
        screen == SCREEN_SETTINGS_TRANSMITTER ||
        screen == SCREEN_SETTINGS_RECEIVER;
}

static UiScreen remapFeatureReturn(UiScreen destination) {
    return isLegacySettingsDestination(destination)
        ? featureReturnScreen
        : destination;
}

static void restoreDomainSelection(UiScreen screen) {
    const int domain = SettingsDomains_forScreen(screen);
    if (domain < 0) return;
    settingsCategory = domain;
    selectedIndex = settingsItemSelections[domain];
    settingsCategoryFocused = false;
}

static void refreshOutputSafetyInput() {
    ModelConfig model;
    RcChannelState channels;
    uint8_t modelIndex = 1;

    if (!SharedState_getActiveModel(model, modelIndex, 0)) return;
    if (!SharedState_getRcSnapshot(channels, 0)) return;

    const int throttleChannel =
        ControlRouter_validateModel(model).throttleOutputChannel;
    if (throttleChannel < 0) {
        outputSafetyThrottleMapped = false;
        outputSafetyThrottlePercent = 0;
        return;
    }

    outputSafetyThrottleMapped = true;
    outputSafetyThrottlePercent =
        ChannelValueUtils_toSignedPercent(channels.channels[throttleChannel]);
}

static void requestOutputSafetyCheck() {
    refreshOutputSafetyInput();
    OutputTestSafety_requestArm(
        outputSafetyThrottleMapped ? outputSafetyThrottlePercent : 100
    );
}

static void updateOutputSafetyCheck() {
    if (currentScreen != SCREEN_OUTPUT_TEST_SAFETY_CHECK) return;

    const unsigned long now = millis();
    if (now - lastOutputSafetyInputMs >= OUTPUT_SAFETY_INPUT_REFRESH_MS) {
        lastOutputSafetyInputMs = now;
        refreshOutputSafetyInput();
    }

    const bool confirmationHeld =
        InputManager_isMidPressed() ||
        UiOutputTestSafetyView_isActionHeld();
    OutputTestSafety_update(
        confirmationHeld,
        outputSafetyThrottleMapped ? outputSafetyThrottlePercent : 100
    );

    if (now - lastOutputSafetyUiMs >= OUTPUT_SAFETY_VIEW_REFRESH_MS) {
        lastOutputSafetyUiMs = now;
        UiManager_updateOutputTestSafetyCheck(
            OutputTestSafety_snapshot(),
            outputSafetyThrottlePercent,
            outputSafetyThrottleMapped
        );
    }
}

static void showCurrentScreen() {
    const int category = SettingsDomains_forScreen(currentScreen);
    if (category >= 0) {
        settingsCategory = category;
        settingsItemSelections[category] = selectedIndex;
    }
    MenuScreenDispatcher_show(
        currentScreen,
        dashboardFocus,
        bottomNav,
        selectedIndex,
        channelMonitorBank,
        settingsCategoryFocused
    );
}

static int currentListCount() {
    return MenuScreenDispatcher_itemCount(currentScreen);
}

static bool activeModelHasChannelConfiguration() {
    ModelConfig model;
    uint8_t modelIndex = 1;
    if (!SharedState_getActiveModel(model, modelIndex, 0)) return true;

    for (const ChannelConfig &channel : model.channels) {
        if (channel.source != SRC_NONE) return true;
    }
    return false;
}

static void openChannelMapFromSetupPrompt() {
    channelSetupPromptVisible = false;
    channelSetupPromptDismissed = true;
    UiManager_hideConfirmation();
    settingsCategory = SETTINGS_DOMAIN_RADIO;
    settingsItemSelections[SETTINGS_DOMAIN_RADIO] = 0;
    settingsCategoryFocused = false;
    selectedIndex = 0;
    featureReturnScreen = SCREEN_SETTINGS_RADIO;
    modelSettingsReturnToActions = false;
    BasicSettingsEditor_handleEnterFromBasicList(4);
}

static void dismissChannelSetupPrompt() {
    channelSetupPromptVisible = false;
    channelSetupPromptDismissed = true;
    UiManager_hideConfirmation();
}

static void updateChannelSetupPrompt() {
    if (ReceiverMatchController_isDecisionVisible()) return;
    const bool configured = activeModelHasChannelConfiguration();
    if (configured) {
        channelSetupPromptDismissed = false;
        if (channelSetupPromptVisible) dismissChannelSetupPrompt();
        return;
    }

    if (
        currentScreen != SCREEN_DASHBOARD ||
        channelSetupPromptVisible ||
        channelSetupPromptDismissed ||
        UiManager_isConfirmationVisible() ||
        AlertCenter_current().visible
    ) return;

    channelSetupPromptVisible = true;
    Backlight_keepAwake();
    UiManager_showChoiceConfirmation(
        "CHANNEL CONFIG NOT FOUND",
        "WOULD YOU LIKE TO SET IT UP NOW?",
        "YES",
        "NO",
        true,
        false,
        false
    );
}

static void goBack() {
    if (DashboardSettingsEditor_ownsScreen(currentScreen)) {
        DashboardSettingsEditor_handleBack(currentScreen);
        return;
    }
    if (RxPowerEditor_ownsScreen(currentScreen)) {
        RxPowerEditor_handleBack(currentScreen);
        return;
    }
    if (FirmwareUpdateEditor_ownsScreen(currentScreen)) {
        FirmwareUpdateEditor_handleBack(currentScreen);
        return;
    }

    if (ReceiverFailsafeSync_ownsScreen(currentScreen)) {
        ReceiverFailsafeSync_handleBack();
        return;
    }

    if (TelemetryMenu_ownsScreen(currentScreen)) {
        TelemetryMenu_handleBack(currentScreen);
        return;
    }

    if (CrsfDeviceMenu_ownsScreen(currentScreen)) {
        CrsfDeviceMenu_handleBack(currentScreen);
        return;
    }

    if (AdvancedSettingsEditor_ownsScreen(currentScreen)) {
        AdvancedSettingsEditor_handleBack(currentScreen);
        return;
    }

    if (TelemetrySettingsEditor_ownsScreen(currentScreen)) {
        TelemetrySettingsEditor_handleBack(currentScreen);
        return;
    }

    if (ProfessionalControlsEditor_ownsScreen(currentScreen)) {
        ProfessionalControlsEditor_handleBack(currentScreen);
        return;
    }

    if (SurfaceSetupEditor_ownsScreen(currentScreen)) {
        SurfaceSetupEditor_handleBack(currentScreen);
        return;
    }

    if (TransmitterSettingsEditor_ownsScreen(currentScreen)) {
        TransmitterSettingsEditor_handleBack(currentScreen);
        return;
    }

    if (FeedbackSettingsEditor_ownsScreen(currentScreen)) {
        FeedbackSettingsEditor_handleBack(currentScreen);
        return;
    }

    if (SystemSettingsEditor_ownsScreen(currentScreen)) {
        SystemSettingsEditor_handleBack(currentScreen);
        return;
    }

    if (ModelTimerEditor_ownsScreen(currentScreen)) {
        ModelTimerEditor_handleBack(currentScreen);
        return;
    }

    if (ModelTransferManager_ownsScreen(currentScreen)) {
        ModelTransferManager_handleBack();
        return;
    }

    if (ModelMenu_ownsScreen(currentScreen)) {
        ModelMenu_handleBack(currentScreen);
        return;
    }

    switch (currentScreen) {
        case SCREEN_SETTINGS_ROOT:
            currentScreen = SCREEN_DASHBOARD;
            selectedIndex = 0;
            resetSettingsNavigationState();
            dashboardFocus = DASH_FOCUS_NONE;
            showCurrentScreen();
            break;

        case SCREEN_SETTINGS_MODEL:
        case SCREEN_SETTINGS_LINK:
        case SCREEN_SETTINGS_RADIO:
        case SCREEN_SETTINGS_SYSTEM:
        case SCREEN_SETTINGS_TOOLS:
            if (modelSettingsReturnToActions) {
                settingsCategoryFocused = false;
                modelSettingsReturnToActions = false;
                ModelMenu_returnFromSettings();
                break;
            }
            currentScreen = SCREEN_DASHBOARD;
            selectedIndex = 0;
            resetSettingsNavigationState();
            dashboardFocus = DASH_FOCUS_NONE;
            showCurrentScreen();
            break;

        case SCREEN_SETTINGS_BASIC:
        case SCREEN_SETTINGS_ADVANCED:
        case SCREEN_SETTINGS_TRANSMITTER:
        case SCREEN_SETTINGS_RECEIVER:
            currentScreen = SCREEN_DASHBOARD;
            selectedIndex = 0;
            resetSettingsNavigationState();
            dashboardFocus = DASH_FOCUS_NONE;
            showCurrentScreen();
            break;

        case SCREEN_CHANNEL_MONITOR:
            if (dashboardQuickReturn) {
                dashboardQuickReturn = false;
                currentScreen = SCREEN_DASHBOARD;
                dashboardFocus = DASH_FOCUS_NONE;
            } else {
                currentScreen = featureReturnScreen;
                restoreDomainSelection(currentScreen);
            }
            showCurrentScreen();
            break;

        case SCREEN_SERVO_VIEW:
            if (dashboardQuickReturn) {
                dashboardQuickReturn = false;
                currentScreen = SCREEN_DASHBOARD;
                dashboardFocus = DASH_FOCUS_NONE;
            } else {
                currentScreen = featureReturnScreen;
                restoreDomainSelection(currentScreen);
            }
            showCurrentScreen();
            break;

        case SCREEN_OUTPUT_TEST_SAFETY_CHECK:
            OutputTestSafety_cancel();
            currentScreen = featureReturnScreen;
            restoreDomainSelection(currentScreen);
            showCurrentScreen();
            break;

        default:
            if (BasicSettingsEditor_ownsScreen(currentScreen)) {
                BasicSettingsEditor_BackResult result =
                    BasicSettingsEditor_handleBack(currentScreen);
                if (result == BASIC_SETTINGS_BACK_TO_BASIC_LIST) {
                    // Keep the Basic Settings item that opened the editor
                    // selected; the editor owns its own channel/field focus.
                }
            } else {
                currentScreen = SCREEN_DASHBOARD;
                dashboardFocus = DASH_FOCUS_NONE;
                showCurrentScreen();
            }
            break;
    }
}

static bool activateDashboardAction(int action) {
    if (action >= UI_GLOBAL_ACTION_DASHBOARD_CARD_1 &&
        action <= UI_GLOBAL_ACTION_DASHBOARD_CARD_2) {
        ModelConfig active;
        uint8_t index = activeModelIndex;
        if (!SharedState_getActiveModel(active, index, 0)) return false;
        action = DashboardConfig_cardAction(active.dashboard.cards[
            action - UI_GLOBAL_ACTION_DASHBOARD_CARD_1]);
    } else if (action >= UI_GLOBAL_ACTION_DASHBOARD_QUICK_1 &&
        action <= UI_GLOBAL_ACTION_DASHBOARD_QUICK_4) {
        ModelConfig active;
        uint8_t index = activeModelIndex;
        if (!SharedState_getActiveModel(active, index, 0)) return false;
        action = DashboardConfig_shortcutAction(active.dashboard.shortcuts[
            action - UI_GLOBAL_ACTION_DASHBOARD_QUICK_1]);
    }
    switch (action) {
        case UI_GLOBAL_ACTION_DASHBOARD_MODEL:
            dashboardQuickReturn = false;
            modelSettingsReturnToActions = false;
            ModelMenu_open();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_BATTERY:
            dashboardQuickReturn = true;
            RxPowerEditor_openRx();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_TIMER:
            ModelTimer_toggle(0);
            MenuTimerUi_update();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_TIMER_2:
            ModelTimer_toggle(1);
            MenuTimerUi_update();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_TIMER_1_RESET:
            ModelTimer_reset(0);
            MenuTimerUi_update();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_TIMER_2_RESET:
            ModelTimer_reset(1);
            MenuTimerUi_update();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_TX:
            dashboardQuickReturn = true;
            TelemetryMenu_open();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_SPEED_RUN:
            dashboardQuickReturn = true;
            TelemetryMenu_openSpeedRun();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_LAP_TIMER:
            dashboardQuickReturn = true;
            TelemetryMenu_openLapTimer();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_RECEIVER:
            dashboardQuickReturn = true;
            CrsfDeviceMenu_open();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_TIMER_SETTINGS:
            dashboardQuickReturn = true;
            ModelTimerEditor_openFromTransmitterList(TX_MENU_TIMER);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_CLOCK:
            // Both clock entry points must edit the same global setting.
            dashboardQuickReturn = true;
            FeedbackSettingsEditor_openSection(FEEDBACK_SECTION_TIME);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_TRIM:
            dashboardQuickReturn = true;
            BasicSettingsEditor_handleEnterFromBasicList(2);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_SERVO:
            dashboardQuickReturn = true;
            currentScreen = SCREEN_SERVO_VIEW;
            showCurrentScreen();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_EXPO:
            dashboardQuickReturn = true;
            BasicSettingsEditor_handleEnterFromBasicList(3);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_MIXERS:
            dashboardQuickReturn = true;
            AdvancedSettingsEditor_openFromAdvancedList(5);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_CHANNEL_MONITOR:
            dashboardQuickReturn = true;
            currentScreen = SCREEN_CHANNEL_MONITOR;
            channelMonitorBank = 0;
            showCurrentScreen();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_SETTINGS:
            dashboardQuickReturn = false;
            bottomNav = BOTTOM_SETTINGS;
            currentScreen = SCREEN_SETTINGS_ROOT;
            selectedIndex = settingsCategory;
            settingsCategoryFocused = true;
            modelSettingsReturnToActions = false;
            showCurrentScreen();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_ENDPOINTS:
            dashboardQuickReturn = true;
            BasicSettingsEditor_handleEnterFromBasicList(1);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_THROTTLE_HOLD:
            dashboardQuickReturn = true;
            AdvancedSettingsEditor_openFromAdvancedList(1);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_DRIVE_MODES:
            dashboardQuickReturn = true;
            SurfaceSetupEditor_openFromAdvancedList(6);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_ABS:
            dashboardQuickReturn = true;
            AdvancedSettingsEditor_openFromAdvancedList(3);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_4WS:
            dashboardQuickReturn = true;
            SurfaceSetupEditor_openFromAdvancedList(7);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_FAILSAFE:
            dashboardQuickReturn = true;
            AdvancedSettingsEditor_openFromAdvancedList(4);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_CONTROL_ASSIGNMENTS:
            dashboardQuickReturn = true;
            ProfessionalControlsEditor_openFromAdvancedList(8);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_TELEMETRY_SENSORS:
            dashboardQuickReturn = true;
            TelemetryMenu_openSensors();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_TELEMETRY_ALERTS:
            dashboardQuickReturn = true;
            TelemetrySettingsEditor_openFromTransmitterList(
                TX_MENU_TELEMETRY_SETTINGS);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_CONTROL_SETUP:
            dashboardQuickReturn = true;
            BasicSettingsEditor_handleEnterFromBasicList(4);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_HOME_EDITOR:
            dashboardQuickReturn = true;
            DashboardSettingsEditor_open();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_TX_BATTERY:
            dashboardQuickReturn = true;
            RxPowerEditor_openTx();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_REVERSE:
            dashboardQuickReturn = true;
            BasicSettingsEditor_handleEnterFromBasicList(0);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_THROTTLE_CURVE:
            dashboardQuickReturn = true;
            AdvancedSettingsEditor_openFromAdvancedList(0);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_STEERING_SPEED:
            dashboardQuickReturn = true;
            AdvancedSettingsEditor_openFromAdvancedList(2);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_THROTTLE_SPEED:
            dashboardQuickReturn = true;
            ProfessionalControlsEditor_openFromAdvancedList(9);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_DUAL_ESC:
            dashboardQuickReturn = true;
            SurfaceSetupEditor_openFromAdvancedList(8);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_THROTTLE_PUNCH:
            dashboardQuickReturn = true;
            SurfaceSetupEditor_openFromAdvancedList(9);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_ENGINE_CUT:
            dashboardQuickReturn = true;
            SurfaceSetupEditor_openFromAdvancedList(10);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_DRAG_BRAKE:
            dashboardQuickReturn = true;
            SurfaceSetupEditor_openFromAdvancedList(11);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_SPEED_STEERING:
            dashboardQuickReturn = true;
            SurfaceSetupEditor_openFromAdvancedList(12);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_BRAKE_BIAS:
            dashboardQuickReturn = true;
            SurfaceSetupEditor_openFromAdvancedList(13);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_WINCH_LIGHTS:
            dashboardQuickReturn = true;
            SurfaceSetupEditor_openFromAdvancedList(14);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_CRUISE_CONTROL:
            dashboardQuickReturn = true;
            SurfaceSetupEditor_openFromAdvancedList(15);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_THERMAL_PROTECTION:
            dashboardQuickReturn = true;
            SurfaceSetupEditor_openFromAdvancedList(16);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_GYRO_GAIN:
            dashboardQuickReturn = true;
            ProfessionalControlsEditor_openFromAdvancedList(10);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_CUSTOM_ALARMS:
            dashboardQuickReturn = true;
            TelemetryMenu_openAlarms();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_DEAD_ZONE:
            dashboardQuickReturn = true;
            BasicSettingsEditor_handleEnterFromBasicList(5);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_DISPLAY:
            dashboardQuickReturn = true;
            FeedbackSettingsEditor_openSection(FEEDBACK_SECTION_DISPLAY);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_SOUND_VIBRATION:
            dashboardQuickReturn = true;
            FeedbackSettingsEditor_openSection(FEEDBACK_SECTION_VIBRATION);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_LED_INDICATOR:
            dashboardQuickReturn = true;
            FeedbackSettingsEditor_openSection(FEEDBACK_SECTION_LED);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_DATE_TIME:
            dashboardQuickReturn = true;
            FeedbackSettingsEditor_openSection(FEEDBACK_SECTION_TIME);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_THEME:
            dashboardQuickReturn = true;
            SystemSettingsEditor_openFromList(TX_MENU_THEME);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_MODEL_TRANSFER:
            dashboardQuickReturn = true;
            ModelTransferManager_openFromTransmitterList(
                TX_MENU_MODEL_TRANSFER);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_INFORMATION:
            dashboardQuickReturn = true;
            TransmitterSettingsEditor_openFromList(TX_MENU_ABOUT);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_FIRMWARE_UPDATE:
            dashboardQuickReturn = true;
            FirmwareUpdateEditor_openFromSettings(SCREEN_DASHBOARD);
            return true;

        default:
            return false;
    }
}

static void enterCurrentSelection() {
    if (currentScreen == SCREEN_DASHBOARD) {
        const int action = DashboardNavigation_actionForFocus(dashboardFocus);
        if (action >= 0) activateDashboardAction(action);
        return;
    }

    if (currentScreen == SCREEN_SETTINGS_ROOT) {
        settingsCategory = selectedIndex;
        currentScreen = screenForSettingsCategory(settingsCategory);
        selectedIndex = settingsItemSelections[settingsCategory];
        settingsCategoryFocused = false;
        showCurrentScreen();
        return;
    }

    const int domainIndex = SettingsDomains_forScreen(currentScreen);
    if (domainIndex < 0) return;

    const SettingsRoute route = SettingsDomains_route(
        (SettingsDomain)domainIndex,
        selectedIndex
    );
    featureReturnScreen = currentScreen;
    settingsItemSelections[domainIndex] = selectedIndex;

    switch (route.kind) {
        case SETTINGS_ROUTE_BASIC_EDITOR:
            BasicSettingsEditor_handleEnterFromBasicList(route.argument);
            return;
        case SETTINGS_ROUTE_ADVANCED_EDITOR:
            AdvancedSettingsEditor_openFromAdvancedList(route.argument);
            return;
        case SETTINGS_ROUTE_PROFESSIONAL_EDITOR:
            ProfessionalControlsEditor_openFromAdvancedList(route.argument);
            return;
        case SETTINGS_ROUTE_SURFACE_EDITOR:
            SurfaceSetupEditor_openFromAdvancedList(route.argument);
            return;
        case SETTINGS_ROUTE_MODEL_TIMERS:
            ModelTimerEditor_openFromTransmitterList(TX_MENU_TIMER);
            return;
        case SETTINGS_ROUTE_DASHBOARD:
            DashboardSettingsEditor_open();
            return;
        case SETTINGS_ROUTE_TELEMETRY_OVERVIEW:
            TelemetryMenu_open();
            return;
        case SETTINGS_ROUTE_TELEMETRY_SENSORS:
            TelemetryMenu_openSensors();
            return;
        case SETTINGS_ROUTE_CRSF_DEVICES:
            CrsfDeviceMenu_open();
            return;
        case SETTINGS_ROUTE_RX_BATTERY:
            RxPowerEditor_openRxFrom(featureReturnScreen);
            return;
        case SETTINGS_ROUTE_TELEMETRY_ALERTS:
            TelemetrySettingsEditor_openFromTransmitterList(
                TX_MENU_TELEMETRY_SETTINGS
            );
            return;
        case SETTINGS_ROUTE_TELEMETRY_CUSTOM_ALARMS:
            TelemetryMenu_openAlarms();
            return;
        case SETTINGS_ROUTE_RADIO_SYSTEM:
            FeedbackSettingsEditor_openSection(
                (FeedbackSettingsSection)route.argument
            );
            return;
        case SETTINGS_ROUTE_THEME:
            SystemSettingsEditor_openFromList(TX_MENU_THEME);
            return;
        case SETTINGS_ROUTE_RADIO_BATTERY:
            RxPowerEditor_openTxFrom(featureReturnScreen);
            return;
        case SETTINGS_ROUTE_MODEL_TRANSFER:
            ModelTransferManager_openFromTransmitterList(
                TX_MENU_MODEL_TRANSFER
            );
            return;
        case SETTINGS_ROUTE_ABOUT:
            TransmitterSettingsEditor_openFromList(TX_MENU_ABOUT);
            return;
        case SETTINGS_ROUTE_FIRMWARE_UPDATE:
            FirmwareUpdateEditor_openFromSettings(featureReturnScreen);
            return;
        case SETTINGS_ROUTE_FACTORY_RESET:
            TransmitterSettingsEditor_openFactoryResetFromSettings();
            return;
        case SETTINGS_ROUTE_CHANNEL_MONITOR:
            currentScreen = SCREEN_CHANNEL_MONITOR;
            channelMonitorBank = 0;
            showCurrentScreen();
            return;
        case SETTINGS_ROUTE_SERVO_MONITOR:
            currentScreen = SCREEN_SERVO_VIEW;
            showCurrentScreen();
            return;
        case SETTINGS_ROUTE_DEVELOPER_OPTIONS:
            TransmitterSettingsEditor_openFromList(TX_MENU_DEVELOPER);
            return;
        case SETTINGS_ROUTE_EXPERIMENTAL:
            TransmitterSettingsEditor_openFromList(TX_MENU_EXPERIMENTAL);
            return;
        case SETTINGS_ROUTE_NONE:
        default:
            showCurrentScreen();
            return;
    }
}

static void handleDashboardNavigation(
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (UiManager_handleDashboardBuilderNavigation(
            left, right, up, down, mid)) return;
    dashboardFocus = DashboardNavigation_move(
        dashboardFocus,
        left,
        right,
        up,
        down
    );
    if (left || right || up || down) {
        UiManager_setDashboardFocus(dashboardFocus);
    }

    if (mid) {
        enterCurrentSelection();
    }
}

static void transitionMenuState(const MenuEvent &event) {
    switch (event.type) {
        case MENU_EVENT_NOTIFICATION_ACK:
            if (UiNotificationView_isVisible()) {
                InactivityMonitor_noteActivity();
                AlertCenter_acknowledgeCurrent();
            }
            return;

        case MENU_EVENT_BOOT_TIMEOUT:
            currentScreen = SCREEN_DASHBOARD;
            dashboardFocus = DASH_FOCUS_NONE;
            showCurrentScreen();
            return;

        case MENU_EVENT_PREFLIGHT_ACCEPT:
            if (StartupPreflight_accept()) {
                currentScreen = SCREEN_DASHBOARD;
                dashboardFocus = DASH_FOCUS_NONE;
                showCurrentScreen();
            }
            return;

        case MENU_EVENT_NAVIGATION: {
            InactivityMonitor_noteActivity();
            if (Backlight_wakeForInput()) return;
            FeedbackController_request(FEEDBACK_EVENT_KEY);
            if (ReceiverMatchController_isDecisionVisible()) {
                ReceiverMatchController_handleNavigation(event.left, event.mid);
                return;
            }
            if (channelSetupPromptVisible) {
                if (event.mid) openChannelMapFromSetupPrompt();
                else if (event.left) dismissChannelSetupPrompt();
                return;
            }
            if (currentScreen == SCREEN_DASHBOARD) {
                handleDashboardNavigation(
                    event.left,
                    event.right,
                    event.up,
                    event.down,
                    event.mid
                );
            } else {
                handlePageNavigation(
                    event.left,
                    event.right,
                    event.up,
                    event.down,
                    event.mid
                );
            }
            return;
        }

        case MENU_EVENT_TOUCH_ITEM:
        default: {
            InactivityMonitor_noteActivity();
            if (Backlight_wakeForInput()) return;
            FeedbackController_request(FEEDBACK_EVENT_KEY);

            if (ReceiverMatchController_isDecisionVisible()) {
                ReceiverMatchController_handleAction(event.itemIndex);
                return;
            }

            if (channelSetupPromptVisible) {
                if (
                    event.itemIndex == UI_GLOBAL_ACTION_DIALOG_CONFIRM ||
                    event.itemIndex == UI_GLOBAL_ACTION_DIALOG_OK
                ) {
                    openChannelMapFromSetupPrompt();
                } else if (
                    event.itemIndex == UI_GLOBAL_ACTION_DIALOG_CANCEL ||
                    event.itemIndex == UI_GLOBAL_ACTION_BACK
                ) {
                    dismissChannelSetupPrompt();
                }
                return;
            }

            if (event.itemIndex == UI_GLOBAL_ACTION_BACK) {
                goBack();
                return;
            }

            if (event.itemIndex == UI_SETTINGS_ACTION_CLOSE) {
                if (currentScreen == SCREEN_SETTINGS_ROOT) goBack();
                return;
            }

            if (
                event.itemIndex >= UI_SETTINGS_ACTION_CATEGORY_BASE &&
                event.itemIndex <
                    UI_SETTINGS_ACTION_CATEGORY_BASE + SETTINGS_DOMAIN_COUNT
            ) {
                const int previousCategory =
                    SettingsDomains_forScreen(currentScreen);
                if (previousCategory >= 0) {
                    settingsItemSelections[previousCategory] = selectedIndex;
                }
                settingsCategory =
                    event.itemIndex - UI_SETTINGS_ACTION_CATEGORY_BASE;
                currentScreen = screenForSettingsCategory(settingsCategory);
                selectedIndex = settingsItemSelections[settingsCategory];
                settingsCategoryFocused = false;
                if (settingsCategory != SETTINGS_DOMAIN_MODEL) {
                    modelSettingsReturnToActions = false;
                }
                showCurrentScreen();
                return;
            }

            if (
                event.itemIndex >= UI_SETTINGS_ACTION_ITEM_HOLD_BASE &&
                event.itemIndex < UI_SETTINGS_ACTION_ITEM_HOLD_BASE + 64
            ) {
                const int domainIndex = SettingsDomains_forScreen(currentScreen);
                if (domainIndex >= 0) {
                    const int visibleItem = event.itemIndex - UI_SETTINGS_ACTION_ITEM_HOLD_BASE;
                    const int originalItem = SettingsDomains_visibleToOriginal(
                        (SettingsDomain)domainIndex, visibleItem);
                    bool isNowFav = false;
                    const bool favoriteSaved =
                        SettingsDomains_toggleFavorite(
                            (SettingsDomain)domainIndex,
                            visibleItem,
                            isNowFav
                        );
                    FeedbackController_request(FEEDBACK_EVENT_KEY);
                    if (favoriteSaved) {
                        UiManager_showRuntimeToast(
                            isNowFav ? "PINNED TO TOP" : "UNPINNED",
                            isNowFav
                                ? "SETTING STARRED & MOVED TO TOP"
                                : "RETURNED TO NORMAL POSITION"
                        );
                    } else {
                        UiManager_showRuntimeToast(
                            "PIN NOT SAVED",
                            "SETTINGS STORAGE ERROR"
                        );
                    }
                    selectedIndex = SettingsDomains_originalToVisible(
                        (SettingsDomain)domainIndex, originalItem);
                    showCurrentScreen();
                    return;
                }
            }

            if (
                event.itemIndex == UI_GLOBAL_ACTION_DOCK_TELEMETRY ||
                event.itemIndex == UI_GLOBAL_ACTION_DOCK_SETTINGS
            ) {
                if (currentScreen == SCREEN_OUTPUT_TEST_SAFETY_CHECK) {
                    OutputTestSafety_cancel();
                }
                bottomNav = event.itemIndex == UI_GLOBAL_ACTION_DOCK_TELEMETRY
                    ? BOTTOM_TELEMETRY
                    : BOTTOM_SETTINGS;
                if (bottomNav == BOTTOM_TELEMETRY) {
                    dashboardQuickReturn = true;
                    dashboardFocus = DASH_FOCUS_NONE;
                    modelSettingsReturnToActions = false;
                    UiManager_updateBottomDock(bottomNav);
                    TelemetryMenu_open();
                    return;
                }
                currentScreen = SCREEN_SETTINGS_ROOT;
                dashboardFocus = DASH_FOCUS_NONE;
                selectedIndex = bottomNav == BOTTOM_SETTINGS
                    ? settingsCategory
                    : 0;
                settingsCategoryFocused = bottomNav == BOTTOM_SETTINGS;
                modelSettingsReturnToActions = false;
                UiManager_updateBottomDock(bottomNav);
                showCurrentScreen();
                return;
            }

            if (currentScreen == SCREEN_DASHBOARD) {
                if (activateDashboardAction(event.itemIndex)) return;
            }

            if (event.itemIndex == UI_NOTIFICATION_ACTION_OK) {
                AlertCenter_acknowledgeCurrent();
                return;
            }

            if (currentScreen == SCREEN_STARTUP_PREFLIGHT) {
                if (
                    event.itemIndex == UI_PREFLIGHT_ACTION_ENTER &&
                    StartupPreflight_accept()
                ) {
                    currentScreen = SCREEN_DASHBOARD;
                    dashboardFocus = DASH_FOCUS_NONE;
                    showCurrentScreen();
                }
                return;
            }

            if (RxPowerEditor_ownsScreen(currentScreen)) {
                RxPowerEditor_handleTouch(currentScreen, event.itemIndex);
                return;
            }

            if (DashboardSettingsEditor_ownsScreen(currentScreen)) {
                DashboardSettingsEditor_handleTouch(
                    currentScreen,
                    event.itemIndex
                );
                return;
            }

            if (CrsfDeviceMenu_ownsScreen(currentScreen)) {
                CrsfDeviceMenu_handleTouch(currentScreen, event.itemIndex);
                return;
            }

            if (TelemetryMenu_ownsScreen(currentScreen)) {
                TelemetryMenu_handleTouch(currentScreen, event.itemIndex);
                return;
            }

            if (ReceiverFailsafeSync_ownsScreen(currentScreen)) {
                ReceiverFailsafeSync_handleTouch(event.itemIndex);
                return;
            }

            if (ModelMenu_ownsScreen(currentScreen)) {
                ModelMenu_handleTouch(currentScreen, event.itemIndex);
                return;
            }

            if (BasicSettingsEditor_ownsScreen(currentScreen)) {
                BasicSettingsEditor_handleTouch(currentScreen, event.itemIndex);
                return;
            }

            if (AdvancedSettingsEditor_ownsScreen(currentScreen)) {
                AdvancedSettingsEditor_handleTouch(currentScreen, event.itemIndex);
                return;
            }

            if (TelemetrySettingsEditor_ownsScreen(currentScreen)) {
                TelemetrySettingsEditor_handleTouch(
                    currentScreen, event.itemIndex);
                return;
            }

            if (ProfessionalControlsEditor_ownsScreen(currentScreen)) {
                ProfessionalControlsEditor_handleTouch(
                    currentScreen, event.itemIndex);
                return;
            }

            if (SurfaceSetupEditor_ownsScreen(currentScreen)) {
                SurfaceSetupEditor_handleTouch(currentScreen, event.itemIndex);
                return;
            }

            if (TransmitterSettingsEditor_ownsScreen(currentScreen)) {
                TransmitterSettingsEditor_handleTouch(currentScreen, event.itemIndex);
                return;
            }

            if (FeedbackSettingsEditor_ownsScreen(currentScreen)) {
                FeedbackSettingsEditor_handleTouch(
                    currentScreen,
                    event.itemIndex
                );
                return;
            }

            if (FirmwareUpdateEditor_ownsScreen(currentScreen)) {
                FirmwareUpdateEditor_handleTouch(currentScreen, event.itemIndex);
                return;
            }

            if (SystemSettingsEditor_ownsScreen(currentScreen)) {
                SystemSettingsEditor_handleTouch(currentScreen, event.itemIndex);
                return;
            }

            if (ModelTimerEditor_ownsScreen(currentScreen)) {
                ModelTimerEditor_handleTouch(currentScreen, event.itemIndex);
                return;
            }

            if (ModelTransferManager_ownsScreen(currentScreen)) {
                ModelTransferManager_handleTouch(event.itemIndex);
                return;
            }

            if (currentScreen == SCREEN_OUTPUT_TEST_SAFETY_CHECK) {
                requestOutputSafetyCheck();
                return;
            }

            const int count = currentListCount();
            if (event.itemIndex < 0 || event.itemIndex >= count) return;
            selectedIndex = event.itemIndex;
            enterCurrentSelection();
            return;
        }
    }
}

static void handlePageNavigation(
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (currentScreen == SCREEN_BOOT_SPLASH) return;

    if (currentScreen == SCREEN_STARTUP_PREFLIGHT) {
        if (mid) {
            MenuEvent event;
            event.type = MENU_EVENT_PREFLIGHT_ACCEPT;
            transitionMenuState(event);
        }
        return;
    }

    if (RxPowerEditor_ownsScreen(currentScreen)) {
        RxPowerEditor_handleInput(
            currentScreen,
            left,
            right,
            up,
            down,
            mid
        );
        return;
    }

    if (DashboardSettingsEditor_ownsScreen(currentScreen)) {
        DashboardSettingsEditor_handleInput(
            currentScreen,
            left,
            right,
            up,
            down,
            mid
        );
        return;
    }

    if (CrsfDeviceMenu_ownsScreen(currentScreen)) {
        CrsfDeviceMenu_handleInput(
            currentScreen,
            left,
            right,
            up,
            down,
            mid
        );
        return;
    }

    if (TelemetryMenu_ownsScreen(currentScreen)) {
        TelemetryMenu_handleInput(
            currentScreen,
            left,
            right,
            up,
            down,
            mid
        );
        return;
    }

    if (ReceiverFailsafeSync_ownsScreen(currentScreen)) {
        ReceiverFailsafeSync_handleInput(left, right, mid);
        return;
    }

    if (ModelMenu_ownsScreen(currentScreen)) {
        ModelMenu_handleInput(currentScreen, left, right, up, down, mid);
        return;
    }

    if (AdvancedSettingsEditor_ownsScreen(currentScreen)) {
        AdvancedSettingsEditor_handleInput(
            currentScreen,
            left,
            right,
            up,
            down,
            mid
        );
        return;
    }

    if (SurfaceSetupEditor_ownsScreen(currentScreen)) {
        SurfaceSetupEditor_handleInput(
            currentScreen,
            left,
            right,
            up,
            down,
            mid
        );
        return;
    }

    if (TransmitterSettingsEditor_ownsScreen(currentScreen)) {
        TransmitterSettingsEditor_handleInput(
            currentScreen,
            left,
            right,
            up,
            down,
            mid
        );
        return;
    }

    if (TelemetrySettingsEditor_ownsScreen(currentScreen)) {
        TelemetrySettingsEditor_handleInput(
            currentScreen, left, right, up, down, mid);
        return;
    }

    if (ProfessionalControlsEditor_ownsScreen(currentScreen)) {
        ProfessionalControlsEditor_handleInput(
            currentScreen, left, right, up, down, mid);
        return;
    }

    if (FeedbackSettingsEditor_ownsScreen(currentScreen)) {
        FeedbackSettingsEditor_handleInput(
            currentScreen,
            left,
            right,
            up,
            down,
            mid
        );
        return;
    }

    if (FirmwareUpdateEditor_ownsScreen(currentScreen)) {
        FirmwareUpdateEditor_handleInput(
            currentScreen,
            left,
            right,
            up,
            down,
            mid
        );
        return;
    }

    if (SystemSettingsEditor_ownsScreen(currentScreen)) {
        SystemSettingsEditor_handleInput(
            currentScreen,
            left,
            right,
            up,
            down,
            mid
        );
        return;
    }

    if (ModelTimerEditor_ownsScreen(currentScreen)) {
        ModelTimerEditor_handleInput(
            currentScreen,
            left,
            right,
            up,
            down,
            mid
        );
        return;
    }

    if (ModelTransferManager_ownsScreen(currentScreen)) {
        ModelTransferManager_handleInput(left, right, up, down, mid);
        return;
    }

    // The dashboard drawer is a vertical category rail. It can be closed with Back/Left, while Mid or Right
    // expands the selected category into the split settings workspace.
    if (currentScreen == SCREEN_SETTINGS_ROOT) {
        bool selectionChanged = false;

        if (up) {
            selectedIndex = (
                selectedIndex + SETTINGS_DOMAIN_COUNT - 1
            ) % SETTINGS_DOMAIN_COUNT;
            selectionChanged = true;
        } else if (down) {
            selectedIndex = (selectedIndex + 1) % SETTINGS_DOMAIN_COUNT;
            selectionChanged = true;
        } else if (left) {
            goBack();
            return;
        }

        if (selectionChanged) {
            showCurrentScreen();
        }

        if (mid || right) {
            enterCurrentSelection();
        }

        return;
    }

    const int activeSettingsCategory =
        SettingsDomains_forScreen(currentScreen);
    if (activeSettingsCategory >= 0) {
        if (settingsCategoryFocused) {
            if (left || mid) {
                settingsCategoryFocused = false;
                showCurrentScreen();
                return;
            }
            if (up || down) {
                settingsItemSelections[activeSettingsCategory] = selectedIndex;
                settingsCategory = (
                    activeSettingsCategory + (
                        down ? 1 : SETTINGS_DOMAIN_COUNT - 1
                    )
                ) % SETTINGS_DOMAIN_COUNT;
                currentScreen = screenForSettingsCategory(settingsCategory);
                selectedIndex = settingsItemSelections[settingsCategory];
                if (settingsCategory != SETTINGS_DOMAIN_MODEL) {
                    modelSettingsReturnToActions = false;
                }
                showCurrentScreen();
            }
            return;
        }

        if (right) {
            settingsCategoryFocused = true;
            showCurrentScreen();
            return;
        }
        if (left) {
            goBack();
            return;
        }
        const int count = currentListCount();
        if (count > 0 && (up || down)) {
            selectedIndex = (
                selectedIndex + (down ? 1 : count - 1)
            ) % count;
            showCurrentScreen();
        }
        if (mid) enterCurrentSelection();
        return;
    }

    if (left) {
        goBack();
        return;
    }

    if (BasicSettingsEditor_ownsScreen(currentScreen)) {
        BasicSettingsEditor_handleInput(currentScreen, up, down, left, right, mid);
        return;
    }

    if (currentScreen == SCREEN_OUTPUT_TEST_SAFETY_CHECK) {
        if (mid) requestOutputSafetyCheck();
        return;
    }

    if (currentScreen == SCREEN_CHANNEL_MONITOR) {
        return;
    }

    int count = currentListCount();

    if (count > 0) {
        if (up) {
            selectedIndex--;

            if (selectedIndex < 0) {
                selectedIndex = count - 1;
            }

            showCurrentScreen();
        }

        if (down) {
            selectedIndex++;

            if (selectedIndex >= count) {
                selectedIndex = 0;
            }

            showCurrentScreen();
        }

        if (mid || right) {
            enterCurrentSelection();
        }

        return;
    }

    if (mid || right) {
        enterCurrentSelection();
    }
}

static void handleNavigation() {
    if (UiNotificationView_isVisible()) {
        const bool testMid = pendingTestNavigation && pendingTestMid;
        if (pendingTestNavigation) {
            pendingTestNavigation = false;
        }
        if (InputManager_isMidFired() || testMid) {
            MenuEvent event;
            event.type = MENU_EVENT_NOTIFICATION_ACK;
            transitionMenuState(event);
        }
        return;
    }

    SystemMode mode = SharedState_getSystemMode();
    if (mode == SYSTEM_MODE_ERROR) {
        return;
    }

    MenuEvent event;
    event.type = MENU_EVENT_NAVIGATION;
    event.left = InputManager_isNavFired(
        InputManager_navLeftPin(), btnLeft);
    event.right = InputManager_isNavFired(
        InputManager_navRightPin(), btnRight);
    event.up = InputManager_isNavFired(InputManager_navUpPin(), btnUp);
    event.down = InputManager_isNavFired(
        InputManager_navDownPin(), btnDown);
    event.mid = InputManager_isMidFired();
    if (pendingTestNavigation) {
        event.left = event.left || pendingTestLeft;
        event.right = event.right || pendingTestRight;
        event.up = event.up || pendingTestUp;
        event.down = event.down || pendingTestDown;
        event.mid = event.mid || pendingTestMid;
        pendingTestNavigation = false;
    }

    if (!event.left && !event.right && !event.up && !event.down && !event.mid) {
        return;
    }

    transitionMenuState(event);
}

static void basicSettingsEditor_setScreenCallback(UiScreen screen) {
    if (dashboardQuickReturn && screen == SCREEN_SETTINGS_BASIC) {
        dashboardQuickReturn = false;
        currentScreen = SCREEN_DASHBOARD;
        dashboardFocus = DASH_FOCUS_NONE;
        return;
    }
    currentScreen = remapFeatureReturn(screen);
    restoreDomainSelection(currentScreen);
}

static void basicSettingsEditor_redrawCallback() {
    showCurrentScreen();
}

static void advancedSettingsEditorNavigateCallback(UiScreen destination) {
    if (dashboardQuickReturn && destination == SCREEN_SETTINGS_ADVANCED) {
        dashboardQuickReturn = false;
        currentScreen = SCREEN_DASHBOARD;
        dashboardFocus = DASH_FOCUS_NONE;
        showCurrentScreen();
        return;
    }
    currentScreen = remapFeatureReturn(destination);
    restoreDomainSelection(currentScreen);
    showCurrentScreen();
}

static void advancedSettingsEditorRedrawCallback() {
    showCurrentScreen();
}

static void surfaceSetupEditorNavigateCallback(UiScreen destination) {
    currentScreen = remapFeatureReturn(destination);
    restoreDomainSelection(currentScreen);
    showCurrentScreen();
}

static void surfaceSetupEditorRedrawCallback() {
    showCurrentScreen();
}

static void professionalControlsEditorNavigateCallback(UiScreen destination) {
    currentScreen = remapFeatureReturn(destination);
    restoreDomainSelection(currentScreen);
    showCurrentScreen();
}

static void professionalControlsEditorRedrawCallback() {
    showCurrentScreen();
}

static void transmitterSettingsEditorNavigateCallback(UiScreen destination) {
    currentScreen = remapFeatureReturn(destination);
    restoreDomainSelection(currentScreen);
    showCurrentScreen();
}

static void transmitterSettingsEditorRedrawCallback() {
    showCurrentScreen();
}

static void feedbackSettingsEditorNavigateCallback(UiScreen destination) {
    if (dashboardQuickReturn && destination == SCREEN_SETTINGS_TRANSMITTER) {
        dashboardQuickReturn = false;
        currentScreen = SCREEN_DASHBOARD;
        dashboardFocus = DASH_FOCUS_NONE;
        showCurrentScreen();
        return;
    }
    currentScreen = remapFeatureReturn(destination);
    restoreDomainSelection(currentScreen);
    showCurrentScreen();
}

static void feedbackSettingsEditorRedrawCallback() {
    showCurrentScreen();
}

static void systemSettingsEditorNavigateCallback(UiScreen destination) {
    currentScreen = remapFeatureReturn(destination);
    restoreDomainSelection(currentScreen);
    showCurrentScreen();
}

static void systemSettingsEditorRedrawCallback() {
    showCurrentScreen();
}

static void firmwareUpdateEditorNavigateCallback(UiScreen destination) {
    currentScreen = destination;
    if (destination == SCREEN_TX_ABOUT) {
        settingsCategoryFocused = false;
    } else {
        restoreDomainSelection(destination);
    }
    showCurrentScreen();
}

static void firmwareUpdateEditorRedrawCallback() {
    showCurrentScreen();
}

static void modelTimerEditorNavigateCallback(UiScreen destination) {
    if (dashboardQuickReturn && destination == SCREEN_SETTINGS_TRANSMITTER) {
        dashboardQuickReturn = false;
        currentScreen = SCREEN_DASHBOARD;
        dashboardFocus = DASH_FOCUS_NONE;
        showCurrentScreen();
        return;
    }
    currentScreen = remapFeatureReturn(destination);
    restoreDomainSelection(currentScreen);
    showCurrentScreen();
}

static void modelTimerEditorRedrawCallback() {
    showCurrentScreen();
}

static void dashboardSettingsEditorNavigateCallback(UiScreen destination) {
    currentScreen = remapFeatureReturn(destination);
    restoreDomainSelection(currentScreen);
    showCurrentScreen();
}

static void dashboardSettingsEditorRedrawCallback() {
    showCurrentScreen();
}

static void modelTransferNavigateCallback(UiScreen destination) {
    currentScreen = remapFeatureReturn(destination);
    restoreDomainSelection(currentScreen);
    showCurrentScreen();
}

static void modelTransferRedrawCallback() {
    showCurrentScreen();
}

static void modelMenuNavigateCallback(UiScreen destination) {
    currentScreen = destination;
    selectedIndex = 0;
    channelMonitorBank = 0;

    if (destination == SCREEN_DASHBOARD) {
        dashboardFocus = DASH_FOCUS_NONE;
        modelSettingsReturnToActions = false;
    } else if (
        destination == SCREEN_SETTINGS_BASIC ||
        destination == SCREEN_SETTINGS_ADVANCED
    ) {
        settingsCategory = SETTINGS_DOMAIN_MODEL;
        selectedIndex = destination == SCREEN_SETTINGS_BASIC ? 0 : 4;
        settingsItemSelections[SETTINGS_DOMAIN_MODEL] = selectedIndex;
        currentScreen = SCREEN_SETTINGS_MODEL;
        featureReturnScreen = currentScreen;
        modelSettingsReturnToActions = true;
        settingsCategoryFocused = false;
    }

    showCurrentScreen();
}

static void modelMenuActiveChangedCallback(uint8_t modelIndex) {
    activeModelIndex = modelIndex;
    BasicSettingsEditor_setActiveModelIndex(modelIndex);
    AdvancedSettingsEditor_setActiveModelIndex(modelIndex);
    ProfessionalControlsEditor_setActiveModelIndex(modelIndex);
    SurfaceSetupEditor_setActiveModelIndex(modelIndex);
    RuntimeControlManager_resetForModel();
    ModelSignalProcessor_requestDynamicReset();
    ModelTimerEditor_setActiveModelIndex(modelIndex);
    DashboardSettingsEditor_setActiveModelIndex(modelIndex);
    TouchControlManager_setActiveModel(modelIndex);

    ModelConfig model;
    uint8_t sharedIndex = modelIndex;
    if (SharedState_getActiveModel(model, sharedIndex, 0)) {
        RuntimeSafety_configureThrottleHold(
            model.throttleHold.enabled,
            model.throttleHold.holdPercent
        );
        RuntimeSafety_setThrottleHoldActive(false);
        ModelTimer_configure(
            model.timer,
            model.timer2,
            model.timerButtonStartChannel[0],
            model.timerButtonStartChannel[1],
            true
        );
        UiManager_setDashboardConfiguration(model.dashboard);
    }
}

static void modelMenuRedrawCallback() {
    showCurrentScreen();
}

static void crsfDeviceMenuNavigateCallback(UiScreen destination) {
    if (dashboardQuickReturn && destination == SCREEN_SETTINGS_RECEIVER) {
        dashboardQuickReturn = false;
        currentScreen = SCREEN_DASHBOARD;
        dashboardFocus = DASH_FOCUS_NONE;
        showCurrentScreen();
        return;
    }
    currentScreen = remapFeatureReturn(destination);
    restoreDomainSelection(currentScreen);
    showCurrentScreen();
}

static void crsfDeviceMenuRedrawCallback() {
    showCurrentScreen();
}

static void telemetryMenuNavigateCallback(UiScreen destination) {
    if (dashboardQuickReturn &&
        (destination == SCREEN_SETTINGS_RECEIVER ||
         destination == SCREEN_TELEMETRY)) {
        dashboardQuickReturn = false;
        currentScreen = SCREEN_DASHBOARD;
        dashboardFocus = DASH_FOCUS_NONE;
        showCurrentScreen();
        return;
    }

    currentScreen = remapFeatureReturn(destination);
    restoreDomainSelection(currentScreen);
    showCurrentScreen();
}

static void telemetryMenuRedrawCallback() {
    showCurrentScreen();
}

static bool receiverMatchActivateModelCallback(uint8_t modelIndex) {
    if (modelIndex < 1 || modelIndex > ModelManager_getModelCount()) return false;
    ModelConfig model;
    if (!ModelManager_loadModelFromStorage(modelIndex, model)) return false;

    // Re-arm preflight before publishing the replacement model.
    StartupPreflight_requireRecheck();
    if (!SharedState_setActiveModel(
            model,
            modelIndex,
            pdMS_TO_TICKS(MODEL_PUBLISH_TIMEOUT_MS))) {
        return false;
    }
    if (!ModelManager_setActiveModelIndex(modelIndex)) return false;

    UiManager_setModelLabel(
        modelIndex,
        model.name,
        model.vehicleDescription,
        model.imageId
    );
    modelMenuActiveChangedCallback(modelIndex);
    return true;
}

static void receiverMatchOpenCreateModelCallback() {
    ModelMenu_startReceiverModelCreation(
        ReceiverMatchController_modelCreationCompleted);
}

static void receiverMatchOpenAssignmentCallback() {
    ModelMenu_startReceiverAssignment(
        ReceiverMatchController_modelAssignmentSelected);
}

static void receiverMatchReturnToDashboardCallback() {
    currentScreen = SCREEN_DASHBOARD;
    dashboardFocus = DASH_FOCUS_NONE;
    dashboardQuickReturn = false;
    modelSettingsReturnToActions = false;
    showCurrentScreen();
}

static void telemetrySettingsEditorNavigateCallback(UiScreen destination) {
    currentScreen = remapFeatureReturn(destination);
    restoreDomainSelection(currentScreen);
    showCurrentScreen();
}

static void telemetrySettingsEditorRedrawCallback() {
    showCurrentScreen();
}

static void rxPowerEditorNavigateCallback(UiScreen destination) {
    currentScreen = remapFeatureReturn(destination);
    if (destination == SCREEN_DASHBOARD) {
        dashboardQuickReturn = false;
        dashboardFocus = DASH_FOCUS_NONE;
    } else restoreDomainSelection(currentScreen);
    showCurrentScreen();
}

static void rxPowerEditorRedrawCallback() {
    showCurrentScreen();
}

static void receiverFailsafeSyncNavigateCallback(UiScreen destination) {
    currentScreen = destination;
    showCurrentScreen();
}

static void receiverFailsafeSyncRedrawCallback() {
    showCurrentScreen();
}

static void uiItemActivateCallback(int itemIndex) {
    pendingTouchItemIndex = itemIndex;
    pendingTouchEvent = true;
}

static void uiItemFocusCallback(int itemIndex) {
    InactivityMonitor_noteActivity();
    if (itemIndex == UI_GLOBAL_ACTION_DOCK_TELEMETRY) {
        bottomNav = BOTTOM_TELEMETRY;
        return;
    }
    if (itemIndex == UI_GLOBAL_ACTION_DOCK_SETTINGS) {
        bottomNav = BOTTOM_SETTINGS;
        return;
    }
    const DashboardFocus touchedDashboardFocus =
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_MODEL ? DASH_FOCUS_MODEL :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_BATTERY ? DASH_FOCUS_BATTERY :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_TX ? DASH_FOCUS_TX :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_CARD_1 ||
            itemIndex == UI_GLOBAL_ACTION_DASHBOARD_CARD_2 ||
            itemIndex == UI_GLOBAL_ACTION_DASHBOARD_TIMER_1_RESET ||
            itemIndex == UI_GLOBAL_ACTION_DASHBOARD_TIMER_2_RESET ||
            itemIndex == UI_GLOBAL_ACTION_DASHBOARD_TIMER_SETTINGS
                ? DASH_FOCUS_TIMER :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_QUICK_1 ? DASH_FOCUS_TRIM :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_QUICK_2 ? DASH_FOCUS_SERVO :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_QUICK_3 ? DASH_FOCUS_EXPO :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_QUICK_4 ? DASH_FOCUS_MIXERS :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_CHANNEL_MONITOR
            ? DASH_FOCUS_CHANNEL_MONITOR :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_SETTINGS
            ? DASH_FOCUS_SETTINGS : DASH_FOCUS_NONE;
    if (touchedDashboardFocus != DASH_FOCUS_NONE) {
        dashboardFocus = touchedDashboardFocus;
        return;
    }

    if (RxPowerEditor_ownsScreen(currentScreen)) {
        RxPowerEditor_handleFocus(currentScreen, itemIndex);
    } else if (DashboardSettingsEditor_ownsScreen(currentScreen)) {
        DashboardSettingsEditor_handleFocus(currentScreen, itemIndex);
    } else if (CrsfDeviceMenu_ownsScreen(currentScreen)) {
        CrsfDeviceMenu_handleFocus(currentScreen, itemIndex);
    } else if (TelemetryMenu_ownsScreen(currentScreen)) {
        TelemetryMenu_handleFocus(currentScreen, itemIndex);
    } else if (TelemetrySettingsEditor_ownsScreen(currentScreen)) {
        TelemetrySettingsEditor_handleFocus(currentScreen, itemIndex);
    } else if (ModelMenu_ownsScreen(currentScreen)) {
        ModelMenu_handleFocus(currentScreen, itemIndex);
    } else if (BasicSettingsEditor_ownsScreen(currentScreen)) {
        BasicSettingsEditor_handleFocus(currentScreen, itemIndex);
    } else if (AdvancedSettingsEditor_ownsScreen(currentScreen)) {
        AdvancedSettingsEditor_handleFocus(currentScreen, itemIndex);
    } else if (ProfessionalControlsEditor_ownsScreen(currentScreen)) {
        ProfessionalControlsEditor_handleFocus(currentScreen, itemIndex);
    } else if (SurfaceSetupEditor_ownsScreen(currentScreen)) {
        SurfaceSetupEditor_handleFocus(currentScreen, itemIndex);
    } else if (TransmitterSettingsEditor_ownsScreen(currentScreen)) {
        TransmitterSettingsEditor_handleFocus(currentScreen, itemIndex);
    } else if (FeedbackSettingsEditor_ownsScreen(currentScreen)) {
        FeedbackSettingsEditor_handleFocus(currentScreen, itemIndex);
    } else if (FirmwareUpdateEditor_ownsScreen(currentScreen)) {
        FirmwareUpdateEditor_handleFocus(currentScreen, itemIndex);
    } else if (SystemSettingsEditor_ownsScreen(currentScreen)) {
        SystemSettingsEditor_handleFocus(currentScreen, itemIndex);
    } else if (ModelTimerEditor_ownsScreen(currentScreen)) {
        ModelTimerEditor_handleFocus(currentScreen, itemIndex);
    } else if (ModelTransferManager_ownsScreen(currentScreen)) {
        ModelTransferManager_handleFocus(itemIndex);
    } else if (itemIndex >= 0 && itemIndex < currentListCount()) {
        selectedIndex = itemIndex;
    }
}

void MenuManager_begin() {
    const TransmitterSettings transmitterSettings = BatterySafety_settings();
    currentScreen = transmitterSettings.bootSplashEnabled
        ? SCREEN_BOOT_SPLASH
        : SCREEN_DASHBOARD;
    if (!bootSplashClockStarted) bootSplashStartedMs = millis();
    bootSplashDurationMs =
        (uint32_t)transmitterSettings.bootSplashSeconds * 1000UL;
    dashboardFocus = DASH_FOCUS_NONE;
    bottomNav = BOTTOM_TELEMETRY;

    activeModelIndex = 1;
    BasicSettingsEditor_setActiveModelIndex(activeModelIndex);
    selectedIndex = 0;
    channelMonitorBank = 0;
    outputSafetyThrottlePercent = 0;
    outputSafetyThrottleMapped = false;
    lastOutputSafetyInputMs = 0;
    lastOutputSafetyUiMs = 0;
    modelSettingsReturnToActions = false;
    dashboardQuickReturn = false;
    settingsCategory = 0;
    for (int index = 0; index < SETTINGS_DOMAIN_COUNT; index++) {
        settingsItemSelections[index] = 0;
    }
    settingsCategoryFocused = false;
    channelSetupPromptVisible = false;
    channelSetupPromptDismissed = false;

    ModelConfig model;
    uint8_t modelIndex = 1;

    if (SharedState_getActiveModel(model, modelIndex)) {
        activeModelIndex = modelIndex;
        BasicSettingsEditor_setActiveModelIndex(activeModelIndex);
        UiManager_setModelLabel(
            modelIndex,
            model.name,
            model.vehicleDescription,
            model.imageId
        );
        ModelTimer_configure(
            model.timer,
            model.timer2,
            model.timerButtonStartChannel[0],
            model.timerButtonStartChannel[1],
            true
        );
        UiManager_setDashboardConfiguration(model.dashboard);
    }

    UiManager_updateBottomDock(bottomNav);
    UiManager_setDashboardFocus(dashboardFocus);
    MenuTimerUi_update();

    BasicSettingsEditor_begin(
        basicSettingsEditor_setScreenCallback,
        basicSettingsEditor_redrawCallback
    );

    AdvancedSettingsEditor_begin(
        activeModelIndex,
        advancedSettingsEditorNavigateCallback,
        advancedSettingsEditorRedrawCallback
    );

    SurfaceSetupEditor_begin(
        activeModelIndex,
        surfaceSetupEditorNavigateCallback,
        surfaceSetupEditorRedrawCallback
    );

    TransmitterSettingsEditor_begin(
        transmitterSettingsEditorNavigateCallback,
        transmitterSettingsEditorRedrawCallback
    );

    ProfessionalControlsEditor_begin(
        activeModelIndex,
        professionalControlsEditorNavigateCallback,
        professionalControlsEditorRedrawCallback
    );

    FeedbackSettingsEditor_begin(
        feedbackSettingsEditorNavigateCallback,
        feedbackSettingsEditorRedrawCallback
    );

    SystemSettingsEditor_begin(
        systemSettingsEditorNavigateCallback,
        systemSettingsEditorRedrawCallback
    );

    FirmwareUpdateEditor_begin(
        firmwareUpdateEditorNavigateCallback,
        firmwareUpdateEditorRedrawCallback
    );

    ModelTimerEditor_begin(
        activeModelIndex,
        modelTimerEditorNavigateCallback,
        modelTimerEditorRedrawCallback
    );

    DashboardSettingsEditor_begin(
        activeModelIndex,
        dashboardSettingsEditorNavigateCallback,
        dashboardSettingsEditorRedrawCallback
    );

    ModelTransferManager_begin(
        modelTransferNavigateCallback,
        modelTransferRedrawCallback
    );

    ModelMenu_begin(
        activeModelIndex,
        modelMenuNavigateCallback,
        modelMenuActiveChangedCallback,
        modelMenuRedrawCallback
    );

    CrsfDeviceMenu_begin(
        crsfDeviceMenuNavigateCallback,
        crsfDeviceMenuRedrawCallback
    );

    TelemetryMenu_begin(
        telemetryMenuNavigateCallback,
        telemetryMenuRedrawCallback
    );

    ReceiverMatchController_setUiCallbacks(
        receiverMatchActivateModelCallback,
        receiverMatchOpenCreateModelCallback,
        receiverMatchOpenAssignmentCallback,
        receiverMatchReturnToDashboardCallback
    );

    TelemetrySettingsEditor_begin(
        telemetrySettingsEditorNavigateCallback,
        telemetrySettingsEditorRedrawCallback
    );

    RxPowerEditor_begin(
        rxPowerEditorNavigateCallback,
        rxPowerEditorRedrawCallback
    );

    ReceiverFailsafeSync_begin(
        receiverFailsafeSyncNavigateCallback,
        receiverFailsafeSyncRedrawCallback
    );

    UiManager_setItemActivateCallback(uiItemActivateCallback);
    UiManager_setItemFocusCallback(uiItemFocusCallback);

    showCurrentScreen();

    DEBUG_PRINTLN("[SYSTEM] MenuManager ready");
}

void MenuManager_noteBootSplashVisible() {
    bootSplashStartedMs = millis();
    bootSplashClockStarted = true;
    DEBUG_PRINTF(
        "[BOOT] Splash visible at %lums\n",
        (unsigned long)bootSplashStartedMs
    );
}

void MenuManager_update() {
    BatterySafety_update();
    StartupPreflight_update();
    ReceiverMatchController_update();
    if (
        ReceiverMatchController_isDecisionVisible() &&
        channelSetupPromptVisible
    ) {
        dismissChannelSetupPrompt();
    }
    RuntimeSupervisor_update();
    ModelTimer_update();
    InactivityMonitor_update();
    AlertCenter_update();
    if (ReceiverMatchController_isDecisionVisible()) {
        // Receiver matching owns the foreground while a decision is pending.
        UiManager_raiseReceiverMatch();
    }
    ModelTransferManager_update(currentScreen);
    FeedbackSettingsEditor_update(currentScreen);
    if (AlertCenter_current().visible) Backlight_keepAwake();
    updateChannelSetupPrompt();

    if (pendingTouchEvent) {
        MenuEvent event;
        event.type = MENU_EVENT_TOUCH_ITEM;
        event.itemIndex = pendingTouchItemIndex;
        pendingTouchEvent = false;
        pendingTouchItemIndex = -1;
#if SOURCETX_BURN_IN_TEST
        const UiScreen beforeScreen = currentScreen;
        const uint32_t transitionStartedUs = micros();
#endif
        transitionMenuState(event);
#if SOURCETX_BURN_IN_TEST
        const uint32_t transitionUs = micros() - transitionStartedUs;
        static uint32_t longestTransitionUs = 0;
        if (transitionUs >= 100000UL && transitionUs > longestTransitionUs) {
            longestTransitionUs = transitionUs;
            DEBUG_PRINTF(
                "[SOAK][SLOW] touch=%d screen=%d->%d transition=%luus\n",
                event.itemIndex,
                (int)beforeScreen,
                (int)currentScreen,
                (unsigned long)transitionUs);
        }
#endif
    }

    handleNavigation();
    MenuTimerUi_update();
    updateOutputSafetyCheck();
    CrsfDeviceMenu_update(currentScreen);
    ReceiverFailsafeSync_update(currentScreen);
    RxPowerEditor_update(currentScreen);

    static unsigned long lastTelemetryPageRefresh = 0;
    if (
        (
            currentScreen == SCREEN_TELEMETRY ||
            currentScreen == SCREEN_TELEMETRY_LOG ||
            currentScreen == SCREEN_TELEMETRY_SPEED_RUN ||
            currentScreen == SCREEN_TELEMETRY_LAP_TIMER
        ) &&
        millis() - lastTelemetryPageRefresh >
            (currentScreen == SCREEN_TELEMETRY_LAP_TIMER
                ? TELEMETRY_LAP_REFRESH_MS
                : TELEMETRY_PAGE_REFRESH_MS)
    ) {
        lastTelemetryPageRefresh = millis();
        showCurrentScreen();
    }

    if (
        currentScreen == SCREEN_BOOT_SPLASH &&
        millis() - bootSplashStartedMs >= bootSplashDurationMs
    ) {
        MenuEvent event;
        event.type = MENU_EVENT_BOOT_TIMEOUT;
        transitionMenuState(event);
    }

    static unsigned long lastPreflightRefresh = 0;
    if (
        currentScreen == SCREEN_STARTUP_PREFLIGHT &&
        millis() - lastPreflightRefresh > PREFLIGHT_VIEW_REFRESH_MS
    ) {
        lastPreflightRefresh = millis();
        UiManager_showStartupPreflight(StartupPreflight_snapshot());
    }

    static unsigned long lastDiagnosticsRefresh = 0;
    if (
        currentScreen == SCREEN_TX_DIAGNOSTICS &&
        millis() - lastDiagnosticsRefresh > DIAGNOSTICS_VIEW_REFRESH_MS
    ) {
        lastDiagnosticsRefresh = millis();
        showCurrentScreen();
    }

    FirmwareUpdateEditor_update(currentScreen);

    // Keep the unsmoothed calibration reading live without rebuilding the
    // complete value-editor screen or disturbing an in-flight touch.
    static unsigned long lastCalibrationRefresh = 0;
    if (
        currentScreen == SCREEN_BASIC_INPUT_CALIBRATION &&
        millis() - lastCalibrationRefresh > CALIBRATION_LIVE_REFRESH_MS
    ) {
        lastCalibrationRefresh = millis();
        BasicSettingsEditor_refreshInputCalibrationLive(currentScreen);
    }

    static unsigned long lastChannelEditorRefresh = 0;
    if (
        (currentScreen == SCREEN_BASIC_EDIT_ENDPOINTS ||
         currentScreen == SCREEN_BASIC_EDIT_TRIM) &&
        millis() - lastChannelEditorRefresh >
            CHANNEL_EDITOR_LIVE_REFRESH_MS
    ) {
        lastChannelEditorRefresh = millis();
        BasicSettingsEditor_refreshChannelOutputLive(currentScreen);
    }
}

UiScreen MenuManager_currentScreen() {
    return currentScreen;
}

void MenuManager_injectTestTouch(int itemOrAction) {
    if (pendingTouchEvent) return;
    pendingTouchItemIndex = itemOrAction;
    pendingTouchEvent = true;
}

void MenuManager_injectTestNavigation(
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (pendingTestNavigation) return;
    pendingTestLeft = left;
    pendingTestRight = right;
    pendingTestUp = up;
    pendingTestDown = down;
    pendingTestMid = mid;
    pendingTestNavigation = true;
}
