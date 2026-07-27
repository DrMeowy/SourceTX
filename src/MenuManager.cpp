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
#include "ModelMenu.h"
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
#include "DisplayController.h"
#include "ModelTimer.h"
#include "ModelTimerEditor.h"
#include "InactivityMonitor.h"
#include "TelemetryMenu.h"
#include "ReceiverFailsafeSync.h"
#include "FeedbackController.h"
#include "DateTimeEditor.h"
#include "MenuScreenDispatcher.h"
#include "MenuTimerUi.h"
#include "UiSettingsSplitView.h"

// ==========================================================
// MENU STATE
// ==========================================================

static ButtonState btnLeft;
static ButtonState btnRight;
static ButtonState btnUp;
static ButtonState btnDown;

static UiScreen currentScreen = SCREEN_DASHBOARD;
static DashboardFocus dashboardFocus = DASH_FOCUS_NONE;
static BottomNavItem bottomNav = BOTTOM_ELRS;

static uint8_t activeModelIndex = 1;

static int selectedIndex = 0;
static uint8_t channelMonitorBank = 0;
static int outputSafetyThrottlePercent = 0;
static bool outputSafetyThrottleMapped = false;
static unsigned long lastOutputSafetyInputMs = 0;
static unsigned long lastOutputSafetyUiMs = 0;
static unsigned long bootSplashStartedMs = 0;
static uint32_t bootSplashDurationMs = DISPLAY_SPLASH_DURATION_MS;
static bool pendingTouchEvent = false;
static int pendingTouchItemIndex = -1;
static bool dashboardQuickReturn = false;
static int settingsCategory = 0;
static int settingsItemSelections[4] = {0, 0, 0, 0};
static bool settingsCategoryFocused = false;

// Settings entered from a model action page return there rather than to the
// global Settings root.
static bool modelSettingsReturnToActions = false;

enum MenuEventType {
    MENU_EVENT_NAVIGATION = 0,
    MENU_EVENT_TOUCH_ITEM,
    MENU_EVENT_SHORT_ACTION,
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
static void handlePageNavigation(
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);

static int settingsCategoryForScreen(UiScreen screen) {
    switch (screen) {
        case SCREEN_SETTINGS_BASIC: return 0;
        case SCREEN_SETTINGS_ADVANCED: return 1;
        case SCREEN_SETTINGS_TRANSMITTER: return 2;
        case SCREEN_SETTINGS_RECEIVER: return 3;
        default: return -1;
    }
}

static UiScreen screenForSettingsCategory(int category) {
    switch (category) {
        case 0: return SCREEN_SETTINGS_BASIC;
        case 1: return SCREEN_SETTINGS_ADVANCED;
        case 2: return SCREEN_SETTINGS_TRANSMITTER;
        case 3: return SCREEN_SETTINGS_RECEIVER;
        default: return SCREEN_SETTINGS_BASIC;
    }
}

// ==========================================================
// HELPERS
// ==========================================================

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

static void beginOutputSafetyCheck() {
    OutputTestSafety_cancel();
    outputSafetyThrottleMapped = false;
    outputSafetyThrottlePercent = 0;
    lastOutputSafetyInputMs = 0;
    lastOutputSafetyUiMs = 0;
    refreshOutputSafetyInput();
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
    if (now - lastOutputSafetyInputMs >= 20) {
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

    if (now - lastOutputSafetyUiMs >= 50) {
        lastOutputSafetyUiMs = now;
        UiManager_updateOutputTestSafetyCheck(
            OutputTestSafety_snapshot(),
            outputSafetyThrottlePercent,
            outputSafetyThrottleMapped
        );
    }
}

static void showCurrentScreen() {
    const int category = settingsCategoryForScreen(currentScreen);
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

// ==========================================================
// NAVIGATION COUNT
// ==========================================================

static int currentListCount() {
    return MenuScreenDispatcher_itemCount(currentScreen);
}

// ==========================================================
// BACK
// ==========================================================

static void goBack() {
    if (FirmwareUpdateEditor_ownsScreen(currentScreen)) {
        FirmwareUpdateEditor_handleBack(currentScreen);
        return;
    }

    if (DateTimeEditor_ownsScreen(currentScreen)) {
        DateTimeEditor_handleBack(currentScreen);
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

    if (SurfaceSetupEditor_ownsScreen(currentScreen)) {
        SurfaceSetupEditor_handleBack(currentScreen);
        return;
    }

    if (TransmitterSettingsEditor_ownsScreen(currentScreen)) {
        TransmitterSettingsEditor_handleBack(currentScreen);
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

    if (ModelMenu_ownsScreen(currentScreen)) {
        ModelMenu_handleBack(currentScreen);
        return;
    }

    switch (currentScreen) {
        case SCREEN_ELRS:
        case SCREEN_SETTINGS_ROOT:
            currentScreen = SCREEN_DASHBOARD;
            selectedIndex = 0;
            settingsCategoryFocused = false;
            dashboardFocus = DASH_FOCUS_NONE;
            showCurrentScreen();
            break;

        case SCREEN_SETTINGS_BASIC:
        case SCREEN_SETTINGS_ADVANCED:
            if (modelSettingsReturnToActions) {
                settingsCategoryFocused = false;
                modelSettingsReturnToActions = false;
                ModelMenu_returnFromSettings();
                break;
            }
            currentScreen = SCREEN_DASHBOARD;
            selectedIndex = 0;
            settingsCategoryFocused = false;
            dashboardFocus = DASH_FOCUS_NONE;
            showCurrentScreen();
            break;

        case SCREEN_SETTINGS_TRANSMITTER:
        case SCREEN_SETTINGS_RECEIVER:
            currentScreen = SCREEN_DASHBOARD;
            selectedIndex = 0;
            settingsCategoryFocused = false;
            dashboardFocus = DASH_FOCUS_NONE;
            showCurrentScreen();
            break;

        case SCREEN_INPUT_MONITOR:
            currentScreen = SCREEN_SETTINGS_RECEIVER;
            selectedIndex = 0;
            settingsCategoryFocused = false;
            showCurrentScreen();
            break;

        case SCREEN_CHANNEL_MONITOR:
            if (dashboardQuickReturn) {
                dashboardQuickReturn = false;
                currentScreen = SCREEN_DASHBOARD;
                dashboardFocus = DASH_FOCUS_NONE;
            } else {
                currentScreen = SCREEN_SETTINGS_RECEIVER;
                selectedIndex = 1;
                settingsCategoryFocused = false;
            }
            showCurrentScreen();
            break;

        case SCREEN_SERVO_VIEW:
            if (dashboardQuickReturn) {
                dashboardQuickReturn = false;
                currentScreen = SCREEN_DASHBOARD;
                dashboardFocus = DASH_FOCUS_NONE;
            } else {
                currentScreen = SCREEN_SETTINGS_RECEIVER;
                selectedIndex = 2;
                settingsCategoryFocused = false;
            }
            showCurrentScreen();
            break;

        case SCREEN_OUTPUT_TEST_SAFETY_CHECK:
            OutputTestSafety_cancel();
            currentScreen = SCREEN_SETTINGS_RECEIVER;
            selectedIndex = 3;
            settingsCategoryFocused = false;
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

// ==========================================================
// ENTER
// ==========================================================

static int dashboardActionForFocus(DashboardFocus focus) {
    switch (focus) {
        case DASH_FOCUS_MODEL: return UI_GLOBAL_ACTION_DASHBOARD_MODEL;
        case DASH_FOCUS_TX: return UI_GLOBAL_ACTION_DASHBOARD_TX;
        case DASH_FOCUS_TIMER: return UI_GLOBAL_ACTION_DASHBOARD_TIMER;
        case DASH_FOCUS_TRIM: return UI_GLOBAL_ACTION_DASHBOARD_TRIM;
        case DASH_FOCUS_SERVO: return UI_GLOBAL_ACTION_DASHBOARD_SERVO;
        case DASH_FOCUS_EXPO: return UI_GLOBAL_ACTION_DASHBOARD_EXPO;
        case DASH_FOCUS_MIXERS: return UI_GLOBAL_ACTION_DASHBOARD_MIXERS;
        case DASH_FOCUS_SETTINGS:
            return UI_GLOBAL_ACTION_DASHBOARD_SETTINGS;
        default: return -1;
    }
}

static bool activateDashboardAction(int action) {
    switch (action) {
        case UI_GLOBAL_ACTION_DASHBOARD_MODEL:
            dashboardQuickReturn = false;
            modelSettingsReturnToActions = false;
            ModelMenu_open();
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
            dashboardQuickReturn = false;
            currentScreen = SCREEN_ELRS;
            selectedIndex = 0;
            showCurrentScreen();
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_TIMER_SETTINGS:
            dashboardQuickReturn = true;
            ModelTimerEditor_openFromTransmitterList(1);
            return true;

        case UI_GLOBAL_ACTION_DASHBOARD_CLOCK:
            dashboardQuickReturn = true;
            DateTimeEditor_openQuick();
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

        default:
            return false;
    }
}

static void enterCurrentSelection() {
    if (currentScreen == SCREEN_DASHBOARD) {
        const int action = dashboardActionForFocus(dashboardFocus);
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

    // Basic Settings items route into BasicSettingsEditor's own flow. DR / Expo
    // owns its combined editor; the remaining channel tools use the shared
    // channel picker, followed by dead zone and calibration. That module owns
    // the transitions and redraw callbacks, so nothing else is needed here.
    if (currentScreen == SCREEN_SETTINGS_BASIC) {
        BasicSettingsEditor_handleEnterFromBasicList(selectedIndex);
        return;
    }

    if (currentScreen == SCREEN_SETTINGS_ADVANCED) {
        if (SurfaceSetupEditor_openFromAdvancedList(selectedIndex)) return;
        if (AdvancedSettingsEditor_openFromAdvancedList(selectedIndex)) return;
    }

    if (currentScreen == SCREEN_SETTINGS_TRANSMITTER) {
        if (DateTimeEditor_openFromTransmitterList(selectedIndex)) return;
        if (ModelTimerEditor_openFromTransmitterList(selectedIndex)) return;
        if (SystemSettingsEditor_openFromList(selectedIndex)) return;
        if (TransmitterSettingsEditor_openFromList(selectedIndex)) return;
    }

    if (currentScreen == SCREEN_SETTINGS_RECEIVER && selectedIndex == 0) {
        currentScreen = SCREEN_INPUT_MONITOR;
        showCurrentScreen();
        return;
    }

    if (currentScreen == SCREEN_SETTINGS_RECEIVER && selectedIndex == 1) {
        currentScreen = SCREEN_CHANNEL_MONITOR;
        channelMonitorBank = 0;
        showCurrentScreen();
        return;
    }

    if (currentScreen == SCREEN_SETTINGS_RECEIVER && selectedIndex == 2) {
        currentScreen = SCREEN_SERVO_VIEW;
        showCurrentScreen();
        return;
    }

    if (currentScreen == SCREEN_SETTINGS_RECEIVER && selectedIndex == 3) {
        beginOutputSafetyCheck();
        currentScreen = SCREEN_OUTPUT_TEST_SAFETY_CHECK;
        showCurrentScreen();
        return;
    }

    if (currentScreen == SCREEN_SETTINGS_RECEIVER && selectedIndex == 4) {
        TelemetryMenu_open();
        return;
    }

    if (currentScreen == SCREEN_SETTINGS_RECEIVER && selectedIndex == 5) {
        CrsfDeviceMenu_open();
        return;
    }

    // Placeholder behavior for deeper settings not yet built out
    // (Advanced, Transmitter, Receiver -- later stages).
    if (
        currentScreen == SCREEN_SETTINGS_ADVANCED ||
        currentScreen == SCREEN_SETTINGS_TRANSMITTER ||
        currentScreen == SCREEN_SETTINGS_RECEIVER
    ) {
        showCurrentScreen();
        return;
    }
}

// ==========================================================
// DASHBOARD NAVIGATION
// ==========================================================

static void handleDashboardNavigation(
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    static const DashboardFocus TOP_ROW[4] = {
        DASH_FOCUS_MODEL,
        DASH_FOCUS_TX,
        DASH_FOCUS_TIMER,
        DASH_FOCUS_SETTINGS
    };
    static const DashboardFocus BOTTOM_ROW[4] = {
        DASH_FOCUS_TRIM,
        DASH_FOCUS_SERVO,
        DASH_FOCUS_EXPO,
        DASH_FOCUS_MIXERS
    };

    int column = 0;
    bool topRow = false;
    bool found = false;
    for (int index = 0; index < 4; index++) {
        if (dashboardFocus == TOP_ROW[index]) {
            column = index;
            topRow = true;
            found = true;
            break;
        }
        if (dashboardFocus == BOTTOM_ROW[index]) {
            column = index;
            topRow = false;
            found = true;
            break;
        }
    }
    if (!found) dashboardFocus = BOTTOM_ROW[0];

    if (left || right) {
        column = (column + (right ? 1 : 3)) % 4;
        dashboardFocus = topRow ? TOP_ROW[column] : BOTTOM_ROW[column];
    }
    if (up) dashboardFocus = TOP_ROW[column];
    if (down) dashboardFocus = BOTTOM_ROW[column];
    if (left || right || up || down) {
        UiManager_setDashboardFocus(dashboardFocus);
    }

    if (mid) {
        enterCurrentSelection();
    }
}

// ==========================================================
// PAGE NAVIGATION
// ==========================================================

static void transitionMenuState(const MenuEvent &event) {
    switch (event.type) {
        case MENU_EVENT_NOTIFICATION_ACK:
            if (UiNotificationView_isVisible()) {
                InactivityMonitor_noteActivity();
                AlertCenter_acknowledgeCurrent();
            }
            return;

        case MENU_EVENT_SHORT_ACTION:
            DisplayController_keepAwake();
            InactivityMonitor_noteActivity();
            if (StartupPreflight_isAccepted()) {
                RuntimeSafety_toggleThrottleHold();
                if (currentScreen == SCREEN_ADV_THROTTLE_HOLD) {
                    showCurrentScreen();
                }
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
            if (DisplayController_wakeForInput()) return;
            FeedbackController_request(FEEDBACK_EVENT_KEY);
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
            if (DisplayController_wakeForInput()) return;
            FeedbackController_request(FEEDBACK_EVENT_KEY);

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
                    UI_SETTINGS_ACTION_CATEGORY_BASE + 4
            ) {
                const int previousCategory =
                    settingsCategoryForScreen(currentScreen);
                if (previousCategory >= 0) {
                    settingsItemSelections[previousCategory] = selectedIndex;
                }
                settingsCategory =
                    event.itemIndex - UI_SETTINGS_ACTION_CATEGORY_BASE;
                currentScreen = screenForSettingsCategory(settingsCategory);
                selectedIndex = settingsItemSelections[settingsCategory];
                settingsCategoryFocused = false;
                if (settingsCategory > 1) {
                    modelSettingsReturnToActions = false;
                }
                showCurrentScreen();
                return;
            }

            if (
                event.itemIndex == UI_GLOBAL_ACTION_DOCK_ELRS ||
                event.itemIndex == UI_GLOBAL_ACTION_DOCK_SETTINGS
            ) {
                if (currentScreen == SCREEN_OUTPUT_TEST_SAFETY_CHECK) {
                    OutputTestSafety_cancel();
                }
                bottomNav = event.itemIndex == UI_GLOBAL_ACTION_DOCK_ELRS
                    ? BOTTOM_ELRS
                    : BOTTOM_SETTINGS;
                currentScreen = bottomNav == BOTTOM_ELRS
                    ? SCREEN_ELRS
                    : SCREEN_SETTINGS_ROOT;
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

            if (DateTimeEditor_ownsScreen(currentScreen)) {
                DateTimeEditor_handleTouch(currentScreen, event.itemIndex);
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

            if (SurfaceSetupEditor_ownsScreen(currentScreen)) {
                SurfaceSetupEditor_handleTouch(currentScreen, event.itemIndex);
                return;
            }

            if (TransmitterSettingsEditor_ownsScreen(currentScreen)) {
                TransmitterSettingsEditor_handleTouch(currentScreen, event.itemIndex);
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

    if (DateTimeEditor_ownsScreen(currentScreen)) {
        DateTimeEditor_handleInput(
            currentScreen,
            left,
            right,
            up,
            down,
            mid
        );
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

    // The dashboard drawer is a vertical category rail. It can be closed with
    // Back/Left, while Mid or Right expands the selected category into the
    // split settings workspace.
    if (currentScreen == SCREEN_SETTINGS_ROOT) {
        bool selectionChanged = false;

        if (up) {
            selectedIndex = (selectedIndex + 3) % 4;
            selectionChanged = true;
        } else if (down) {
            selectedIndex = (selectedIndex + 1) % 4;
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
        settingsCategoryForScreen(currentScreen);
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
                    activeSettingsCategory + (down ? 1 : 3)
                ) % 4;
                currentScreen = screenForSettingsCategory(settingsCategory);
                selectedIndex = settingsItemSelections[settingsCategory];
                if (settingsCategory > 1) {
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

        if (BasicSettingsEditor_wasCalibrationJustFinished()) {
            // Matches the original inline behavior: land back on
            // "Calibration" (index 6) in the Basic Settings list
            // after the wizard completes, whether it saved
            // successfully or was rejected and restarted.
            // selectedIndex is owned by this file, not
            // BasicSettingsEditor -- see the flag's declaration.
            selectedIndex = 6;
        }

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

// ==========================================================
// NAVIGATION
// ==========================================================

static void handleNavigation() {
    if (UiNotificationView_isVisible()) {
        if (InputManager_isMidFired()) {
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
    event.left = InputManager_isNavFired(NAV_LEFT, btnLeft);
    event.right = InputManager_isNavFired(NAV_RIGHT, btnRight);
    event.up = InputManager_isNavFired(NAV_UP, btnUp);
    event.down = InputManager_isNavFired(NAV_DOWN, btnDown);
    event.mid = InputManager_isMidFired();

    if (!event.left && !event.right && !event.up && !event.down && !event.mid) {
        return;
    }

    transitionMenuState(event);
}

// ==========================================================
// CALLBACKS FOR BasicSettingsEditor
//
// Small forwarding functions matching
// BasicSettingsEditor_SetScreenFn / BasicSettingsEditor_RedrawFn,
// registered once via BasicSettingsEditor_begin() below. Lets
// BasicSettingsEditor.cpp drive screen transitions without
// #including this file's header (which would create a circular
// #include, since this file already includes
// BasicSettingsEditor.h to call into it).
// ==========================================================

static void basicSettingsEditor_setScreenCallback(UiScreen screen) {
    if (dashboardQuickReturn && screen == SCREEN_SETTINGS_BASIC) {
        dashboardQuickReturn = false;
        currentScreen = SCREEN_DASHBOARD;
        dashboardFocus = DASH_FOCUS_NONE;
        return;
    }
    currentScreen = screen;
    if (screen == SCREEN_SETTINGS_BASIC) settingsCategoryFocused = false;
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
    currentScreen = destination;
    if (destination == SCREEN_SETTINGS_ADVANCED) {
        selectedIndex = AdvancedSettingsEditor_lastAdvancedIndex();
        settingsCategoryFocused = false;
    }
    showCurrentScreen();
}

static void advancedSettingsEditorRedrawCallback() {
    showCurrentScreen();
}

static void surfaceSetupEditorNavigateCallback(UiScreen destination) {
    currentScreen = destination;
    if (destination == SCREEN_SETTINGS_ADVANCED) {
        selectedIndex = SurfaceSetupEditor_lastAdvancedIndex();
        settingsCategoryFocused = false;
    }
    showCurrentScreen();
}

static void surfaceSetupEditorRedrawCallback() {
    showCurrentScreen();
}

static void transmitterSettingsEditorNavigateCallback(UiScreen destination) {
    currentScreen = destination;
    if (destination == SCREEN_SETTINGS_TRANSMITTER) {
        selectedIndex = TransmitterSettingsEditor_lastListIndex();
        settingsCategoryFocused = false;
    }
    showCurrentScreen();
}

static void transmitterSettingsEditorRedrawCallback() {
    showCurrentScreen();
}

static void systemSettingsEditorNavigateCallback(UiScreen destination) {
    currentScreen = destination;
    if (destination == SCREEN_SETTINGS_TRANSMITTER) {
        selectedIndex = SystemSettingsEditor_lastListIndex();
        settingsCategoryFocused = false;
    }
    showCurrentScreen();
}

static void systemSettingsEditorRedrawCallback() {
    showCurrentScreen();
}

static void firmwareUpdateEditorNavigateCallback(UiScreen destination) {
    currentScreen = destination;
    if (destination == SCREEN_TX_ABOUT) {
        settingsCategoryFocused = false;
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
    currentScreen = destination;
    if (destination == SCREEN_SETTINGS_TRANSMITTER) {
        selectedIndex = 1;
        settingsCategoryFocused = false;
    }
    showCurrentScreen();
}

static void modelTimerEditorRedrawCallback() {
    showCurrentScreen();
}

static void dateTimeEditorNavigateCallback(UiScreen destination) {
    if (dashboardQuickReturn && destination == SCREEN_SETTINGS_TRANSMITTER) {
        dashboardQuickReturn = false;
        currentScreen = SCREEN_DASHBOARD;
        dashboardFocus = DASH_FOCUS_NONE;
        showCurrentScreen();
        return;
    }
    currentScreen = destination;
    if (destination == SCREEN_SETTINGS_TRANSMITTER) {
        selectedIndex = 12;
        settingsCategoryFocused = false;
    }
    showCurrentScreen();
}

static void dateTimeEditorRedrawCallback() {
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
        modelSettingsReturnToActions = true;
        settingsCategoryFocused = false;
    }

    showCurrentScreen();
}

static void modelMenuActiveChangedCallback(uint8_t modelIndex) {
    activeModelIndex = modelIndex;
    BasicSettingsEditor_setActiveModelIndex(modelIndex);
    AdvancedSettingsEditor_setActiveModelIndex(modelIndex);
    SurfaceSetupEditor_setActiveModelIndex(modelIndex);
    ModelTimerEditor_setActiveModelIndex(modelIndex);
    TouchControlManager_setActiveModel(modelIndex);

    ModelConfig model;
    uint8_t sharedIndex = modelIndex;
    if (SharedState_getActiveModel(model, sharedIndex, 0)) {
        RuntimeSafety_configureThrottleHold(
            model.throttleHold.enabled,
            model.throttleHold.holdPercent
        );
        RuntimeSafety_setThrottleHoldActive(false);
        ModelTimer_configure(model.timer, model.timer2, true);
    }
}

static void modelMenuRedrawCallback() {
    showCurrentScreen();
}

static void crsfDeviceMenuNavigateCallback(UiScreen destination) {
    currentScreen = destination;
    if (destination == SCREEN_SETTINGS_RECEIVER) {
        selectedIndex = 5;
        settingsCategoryFocused = false;
    }
    showCurrentScreen();
}

static void crsfDeviceMenuRedrawCallback() {
    showCurrentScreen();
}

static void telemetryMenuNavigateCallback(UiScreen destination) {
    currentScreen = destination;
    if (destination == SCREEN_SETTINGS_RECEIVER) {
        selectedIndex = 4;
        settingsCategoryFocused = false;
    }
    showCurrentScreen();
}

static void telemetryMenuRedrawCallback() {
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
    if (itemIndex == UI_GLOBAL_ACTION_DOCK_ELRS) {
        bottomNav = BOTTOM_ELRS;
        return;
    }
    if (itemIndex == UI_GLOBAL_ACTION_DOCK_SETTINGS) {
        bottomNav = BOTTOM_SETTINGS;
        return;
    }
    const DashboardFocus touchedDashboardFocus =
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_MODEL ? DASH_FOCUS_MODEL :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_TX ? DASH_FOCUS_TX :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_TIMER ||
            itemIndex == UI_GLOBAL_ACTION_DASHBOARD_TIMER_2 ||
            itemIndex == UI_GLOBAL_ACTION_DASHBOARD_TIMER_1_RESET ||
            itemIndex == UI_GLOBAL_ACTION_DASHBOARD_TIMER_2_RESET ||
            itemIndex == UI_GLOBAL_ACTION_DASHBOARD_TIMER_SETTINGS
                ? DASH_FOCUS_TIMER :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_TRIM ? DASH_FOCUS_TRIM :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_SERVO ? DASH_FOCUS_SERVO :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_EXPO ? DASH_FOCUS_EXPO :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_MIXERS ? DASH_FOCUS_MIXERS :
        itemIndex == UI_GLOBAL_ACTION_DASHBOARD_SETTINGS
            ? DASH_FOCUS_SETTINGS : DASH_FOCUS_NONE;
    if (touchedDashboardFocus != DASH_FOCUS_NONE) {
        dashboardFocus = touchedDashboardFocus;
        return;
    }

    if (CrsfDeviceMenu_ownsScreen(currentScreen)) {
        CrsfDeviceMenu_handleFocus(currentScreen, itemIndex);
    } else if (TelemetryMenu_ownsScreen(currentScreen)) {
        TelemetryMenu_handleFocus(currentScreen, itemIndex);
    } else if (DateTimeEditor_ownsScreen(currentScreen)) {
        DateTimeEditor_handleFocus(currentScreen, itemIndex);
    } else if (ModelMenu_ownsScreen(currentScreen)) {
        ModelMenu_handleFocus(currentScreen, itemIndex);
    } else if (BasicSettingsEditor_ownsScreen(currentScreen)) {
        BasicSettingsEditor_handleFocus(currentScreen, itemIndex);
    } else if (AdvancedSettingsEditor_ownsScreen(currentScreen)) {
        AdvancedSettingsEditor_handleFocus(currentScreen, itemIndex);
    } else if (SurfaceSetupEditor_ownsScreen(currentScreen)) {
        SurfaceSetupEditor_handleFocus(currentScreen, itemIndex);
    } else if (TransmitterSettingsEditor_ownsScreen(currentScreen)) {
        TransmitterSettingsEditor_handleFocus(currentScreen, itemIndex);
    } else if (FirmwareUpdateEditor_ownsScreen(currentScreen)) {
        FirmwareUpdateEditor_handleFocus(currentScreen, itemIndex);
    } else if (SystemSettingsEditor_ownsScreen(currentScreen)) {
        SystemSettingsEditor_handleFocus(currentScreen, itemIndex);
    } else if (ModelTimerEditor_ownsScreen(currentScreen)) {
        ModelTimerEditor_handleFocus(currentScreen, itemIndex);
    } else if (itemIndex >= 0 && itemIndex < currentListCount()) {
        selectedIndex = itemIndex;
    }
}

// ==========================================================
// PUBLIC
// ==========================================================

void MenuManager_begin() {
    const TransmitterSettings transmitterSettings = BatterySafety_settings();
    currentScreen = transmitterSettings.bootSplashEnabled
        ? SCREEN_BOOT_SPLASH
        : SCREEN_DASHBOARD;
    bootSplashStartedMs = millis();
    bootSplashDurationMs =
        (uint32_t)transmitterSettings.bootSplashSeconds * 1000UL;
    dashboardFocus = DASH_FOCUS_NONE;
    bottomNav = BOTTOM_ELRS;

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
    for (int index = 0; index < 4; index++) settingsItemSelections[index] = 0;
    settingsCategoryFocused = false;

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
        ModelTimer_configure(model.timer, model.timer2, true);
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

    DateTimeEditor_begin(
        dateTimeEditorNavigateCallback,
        dateTimeEditorRedrawCallback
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

    ReceiverFailsafeSync_begin(
        receiverFailsafeSyncNavigateCallback,
        receiverFailsafeSyncRedrawCallback
    );

    UiManager_setItemActivateCallback(uiItemActivateCallback);
    UiManager_setItemFocusCallback(uiItemFocusCallback);

    showCurrentScreen();

    DEBUG_PRINTLN("[SYSTEM] MenuManager ready");
}

void MenuManager_update() {
    BatterySafety_update();
    StartupPreflight_update();
    RuntimeSupervisor_update();
    ModelTimer_update();
    InactivityMonitor_update();
    AlertCenter_update();
    if (AlertCenter_current().visible) DisplayController_keepAwake();

    if (pendingTouchEvent) {
        MenuEvent event;
        event.type = MENU_EVENT_TOUCH_ITEM;
        event.itemIndex = pendingTouchItemIndex;
        pendingTouchEvent = false;
        pendingTouchItemIndex = -1;
        transitionMenuState(event);
    }

    if (InputManager_takeActionButtonShortPress()) {
        MenuEvent event;
        event.type = MENU_EVENT_SHORT_ACTION;
        transitionMenuState(event);
    }

    handleNavigation();
    MenuTimerUi_update();
    updateOutputSafetyCheck();
    CrsfDeviceMenu_update(currentScreen);
    ReceiverFailsafeSync_update(currentScreen);

    static unsigned long lastTelemetryPageRefresh = 0;
    if (
        TelemetryMenu_ownsScreen(currentScreen) &&
        currentScreen != SCREEN_TELEMETRY &&
        millis() - lastTelemetryPageRefresh > 500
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
        millis() - lastPreflightRefresh > 50
    ) {
        lastPreflightRefresh = millis();
        UiManager_showStartupPreflight(StartupPreflight_snapshot());
    }

    static unsigned long lastDiagnosticsRefresh = 0;
    if (
        currentScreen == SCREEN_TX_DIAGNOSTICS &&
        millis() - lastDiagnosticsRefresh > 500
    ) {
        lastDiagnosticsRefresh = millis();
        showCurrentScreen();
    }

    static unsigned long lastUpdatePageRefresh = 0;
    if (
        currentScreen == SCREEN_TX_UPDATE_WIFI &&
        millis() - lastUpdatePageRefresh > 500
    ) {
        lastUpdatePageRefresh = millis();
        showCurrentScreen();
    }

    // Keep ELRS page live while open.
    static unsigned long lastElrsPageRefresh = 0;
    if (
        currentScreen == SCREEN_ELRS &&
        millis() - lastElrsPageRefresh > 250
    ) {
        lastElrsPageRefresh = millis();
        MenuScreenDispatcher_refreshElrs();
    }

    // The calibration wizard displays the unsmoothed ADC reading.
    // Refresh it independently of button events so LIVE follows the
    // steering/throttle controls while the user moves them.
    static unsigned long lastCalibrationRefresh = 0;
    if (
        currentScreen == SCREEN_BASIC_CALIBRATION &&
        millis() - lastCalibrationRefresh > 100
    ) {
        lastCalibrationRefresh = millis();
        showCurrentScreen();
    }
}
