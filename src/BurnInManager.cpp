#include "BurnInManager.h"

#if SOURCETX_BURN_IN_TEST

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>
#include <lvgl.h>
#include <stdio.h>
#include <string.h>

#include "Debug.h"
#include "BatterySafety.h"
#include "Backlight.h"
#include "DebugPerformanceMonitor.h"
#include "FeedbackController.h"
#include "FirmwareSelfTest.h"
#include "InactivityMonitor.h"
#include "MenuManager.h"
#include "MenuScreenDispatcher.h"
#include "ModelManager.h"
#include "ModelSignalProcessor.h"
#include "RadioInputMap.h"
#include "ModelTimer.h"
#include "RuntimeControlManager.h"
#include "RuntimeSafety.h"
#include "RuntimeSupervisor.h"
#include "SettingsDomains.h"
#include "SharedState.h"
#include "SourceTxUpdater.h"
#include "StatusIndicatorController.h"
#include "StatusIndicatorSettings.h"
#include "UiGlobalActions.h"
#include "UiInputMapView.h"
#include "UiManager.h"
#include "UiDashboardTouchView.h"
#include "UiNotificationView.h"
#include "UiSettingsSplitView.h"
#include "UiTabbedMenuView.h"
#include "UiThemeSettingsView.h"

namespace {

constexpr uint32_t HEALTH_LOG_PERIOD_MS = 15000;
constexpr uint32_t SCREEN_ESCAPE_MS = 90000;
constexpr uint32_t UPDATE_ESCAPE_MS = 20000;
constexpr uint32_t SAFETY_REASSERT_MS = 250;
constexpr uint32_t SCRIPT_EVENT_PERIOD_MS = 700;
constexpr uint32_t SCROLL_EVENT_PERIOD_MS = 45;
constexpr uint32_t DASHBOARD_REBUILD_PERIOD_MS = 45000;
// Include the hidden experimental route as well as the public settings domains. Reserved enum slots remain
// in the range so the coverage index stays compatible with crash-state screen values.
constexpr int SCREEN_COUNT = (int)SCREEN_TX_EXPERIMENTAL_SETTINGS + 1;

enum ScriptRoute : uint8_t {
    SCRIPT_SETTINGS = 0,
    SCRIPT_MODEL,
    SCRIPT_DASHBOARD,
    SCRIPT_STRESS
};

uint32_t startedMs = 0;
uint32_t lastHealthLogMs = 0;
uint32_t lastSafetyMs = 0;
uint32_t lastScriptEventMs = 0;
uint32_t lastScrollEventMs = 0;
uint32_t lastDashboardRebuildMs = 0;
uint32_t scriptPauseUntilMs = 0;
uint32_t screenEnteredMs = 0;
UiScreen lastScreen = SCREEN_DASHBOARD;
bool seenScreens[SCREEN_COUNT] = {false};
uint16_t seenScreenCount = 0;
uint32_t objectHighWater = 0;
uint32_t stableObjectBaseline = 0;
uint32_t stableBaselineAtMs = 0;
uint32_t heapBaseline = 0;
uint32_t lastCpuSampleUs = 0;
configRUN_TIME_COUNTER_TYPE lastIdleRuntime[2] = {0, 0};
uint32_t lastLoopUs = 0;
uint64_t loopTotalUs = 0;
uint32_t loopPeakUs = 0;
uint32_t loopSamples = 0;
ScriptRoute scriptRoute = SCRIPT_SETTINGS;
uint8_t settingsCategory = 0;
int settingsItem = 0;
uint8_t settingsItemVisit = 0;
bool settingsItemActive = false;
uint8_t editorStep = 0;
uint8_t modelActionStep = 0;
bool modelActionsExpanded = false;
uint8_t dashboardActionStep = 0;
uint32_t stressStep = 0;
bool stressItemActive = false;
bool scrollDown = true;
bool deferredChecksRun = false;
bool userStateCaptured = false;
bool userStateRestored = false;
uint8_t savedModelIndex = 1;
ModelConfig savedModel;
TransmitterSettings savedTransmitterSettings;
RadioControlSettings savedRadioControls;
UiAccentColor savedAccent = UI_ACCENT_BLUE;
StatusIndicatorSettings savedStatusIndicator;
bool savedStatusIndicatorValid = false;
bool savedPerformanceOverlayEnabled = false;

constexpr int MODEL_ACTIONS_TO_VISIT[] = {
    UI_GLOBAL_ACTION_MODEL_RENAME,
    UI_GLOBAL_ACTION_MODEL_DESCRIPTION,
    UI_GLOBAL_ACTION_MODEL_IMAGE_NEXT
};
constexpr int DASHBOARD_ACTIONS_TO_VISIT[] = {
    UI_GLOBAL_ACTION_DASHBOARD_BATTERY,
    UI_GLOBAL_ACTION_DASHBOARD_TX,
    UI_GLOBAL_ACTION_DASHBOARD_TIMER_SETTINGS,
    UI_GLOBAL_ACTION_DASHBOARD_CLOCK,
    UI_GLOBAL_ACTION_DASHBOARD_TRIM,
    UI_GLOBAL_ACTION_DASHBOARD_SERVO,
    UI_GLOBAL_ACTION_DASHBOARD_EXPO,
    UI_GLOBAL_ACTION_DASHBOARD_MIXERS,
    UI_GLOBAL_ACTION_DASHBOARD_CHANNEL_MONITOR,
    UI_GLOBAL_ACTION_DASHBOARD_TIMER,
    UI_GLOBAL_ACTION_DASHBOARD_TIMER_2,
    UI_GLOBAL_ACTION_DASHBOARD_TIMER_1_RESET,
    UI_GLOBAL_ACTION_DASHBOARD_TIMER_2_RESET
};

uint32_t countObjects(lv_obj_t *object) {
    if (object == nullptr) return 0;
    uint32_t count = 1;
    const uint32_t children = lv_obj_get_child_count(object);
    for (uint32_t index = 0; index < children; index++) {
        count += countObjects(lv_obj_get_child(object, index));
    }
    return count;
}

bool equivalentModelIdentity(const ModelConfig &left, const ModelConfig &right) {
    return strncmp(left.name, right.name, sizeof(left.name)) == 0 &&
        strncmp(
            left.vehicleDescription,
            right.vehicleDescription,
            sizeof(left.vehicleDescription)) == 0 &&
        left.imageId == right.imageId &&
        memcmp(left.channels, right.channels, sizeof(left.channels)) == 0 &&
        memcmp(&left.throttleCurve, &right.throttleCurve,
            sizeof(left.throttleCurve)) == 0;
}

void exerciseModelCatalog() {
    const uint8_t originalCount = ModelManager_getModelCount();
    const uint8_t originalActive =
        ModelManager_getPersistedActiveModelIndex();
    if (originalCount == 0 || originalCount >= MODEL_COUNT_MAX) {
        DEBUG_PRINTF(
            "[SOAK] Model catalog test skipped: count=%u\n",
            originalCount);
        return;
    }

    ModelConfig original;
    ModelManager_loadModelFromStorage(originalActive, original);
    uint8_t temporaryIndex = 0;
    ModelConfig temporary;
    bool ok = ModelManager_appendDefaultModel(temporaryIndex, temporary) &&
        ModelManager_copyModel(originalActive, temporaryIndex);
    ModelConfig copied;
    ok = ModelManager_loadModelFromStorage(temporaryIndex, copied) && ok;
    ok = equivalentModelIdentity(original, copied) && ok;
    ok = ModelManager_renameModel(temporaryIndex, "SOAK COPY") && ok;
    uint8_t resultingActive = originalActive;
    ok = ModelManager_deleteModel(temporaryIndex, resultingActive) && ok;
    ok = ModelManager_getModelCount() == originalCount && ok;
    ok = ModelManager_setActiveModelIndex(originalActive) && ok;
    ModelConfig restored;
    ok = ModelManager_loadModelFromStorage(originalActive, restored) && ok;
    ok = equivalentModelIdentity(original, restored) && ok;
    SharedState_setActiveModel(restored, originalActive);
    DEBUG_PRINTF(
        "[SOAK] Model create/copy/rename/delete/restore %s\n",
        ok ? "PASS" : "FAIL");
}

void captureUserState() {
    uint8_t modelIndex = 1;
    userStateCaptured = SharedState_getActiveModel(savedModel, modelIndex, 0) &&
        ModelManager_loadTransmitterSettings(savedTransmitterSettings);
    if (!userStateCaptured) {
        DEBUG_PRINTLN("[SOAK][WARN] Could not snapshot user settings");
        return;
    }
    savedModelIndex = modelIndex;
    savedRadioControls = ModelManager_getRadioControlSettings();
    savedAccent = ModelManager_loadUiAccentColor();
    savedStatusIndicatorValid =
        StatusIndicatorSettings_load(savedStatusIndicator);
    if (!savedStatusIndicatorValid) {
        savedStatusIndicator = StatusIndicatorSettings_defaults();
    }
    savedPerformanceOverlayEnabled =
        DebugPerformanceMonitor_isEnabled();
    DEBUG_PRINTLN("[SOAK] User settings snapshot captured");
}

void restoreUserState() {
    if (!userStateCaptured || userStateRestored) return;
    bool ok = ModelManager_saveModelToStorage(savedModelIndex, savedModel);
    ok = SharedState_setActiveModel(savedModel, savedModelIndex, 0) && ok;
    ok = ModelManager_saveRadioControlSettings(savedRadioControls) && ok;
    ok = ModelManager_saveTransmitterSettings(savedTransmitterSettings) && ok;
    ok = ModelManager_saveUiAccentColor(savedAccent) && ok;
    ok = StatusIndicatorSettings_save(savedStatusIndicator) && ok;
    BatterySafety_configure(savedTransmitterSettings);
    Backlight_configure(savedTransmitterSettings);
    FeedbackController_configure(savedTransmitterSettings);
    StatusIndicatorController_configure(savedStatusIndicator);
    InactivityMonitor_configure(savedTransmitterSettings);
    UiManager_applyTheme(savedTransmitterSettings.themeMode, savedAccent);
    ModelTimer_configure(
        savedModel.timer,
        savedModel.timer2,
        savedModel.timerButtonStartChannel[0],
        savedModel.timerButtonStartChannel[1],
        true
    );
    RuntimeControlManager_resetForModel();
    ModelSignalProcessor_requestDynamicReset();
    DebugPerformanceMonitor_setEnabled(savedPerformanceOverlayEnabled);
    userStateRestored = true;
    scriptPauseUntilMs = millis() + 2500UL;
    DEBUG_PRINTF("[SOAK] User settings restore %s\n", ok ? "PASS" : "FAIL");
}

bool isUpdateScreen(UiScreen screen) {
    return screen == SCREEN_TX_UPDATE ||
        screen == SCREEN_TX_UPDATE_WIFI ||
        screen == SCREEN_TX_UPDATE_PASSWORD;
}

bool isSettingsCategoryScreen(UiScreen screen) {
    return SettingsDomains_forScreen(screen) >= 0;
}

UiScreen settingsScreen(uint8_t category) {
    return SettingsDomains_screen((SettingsDomain)category);
}

bool unsafeToActivateFirstItem(UiScreen screen) {
    return screen == SCREEN_OUTPUT_TEST_SAFETY_CHECK ||
        screen == SCREEN_STARTUP_PREFLIGHT ||
        screen == SCREEN_TX_FACTORY_RESET_CONFIRM ||
        screen == SCREEN_MODEL_CONFIRM ||
        screen == SCREEN_CRSF_COMMAND ||
        screen == SCREEN_BASIC_INPUT_CALIBRATION ||
        isUpdateScreen(screen);
}

int safeChildAction(UiScreen screen) {
    // Prefer paths that build a value editor or an inline selector instead of
    // repeatedly toggling the first boolean on every page.
    switch (screen) {
        case SCREEN_ADV_THROTTLE_HOLD: return 1;
        case SCREEN_ADV_STEERING_SPEED: return 1;
        case SCREEN_ADV_BRAKE_ABS: return 1;
        case SCREEN_ADV_MIXES:
            if (settingsItemVisit == 0) {
                return UI_TABBED_MENU_ACTION_TAB_BASE + 1;
            }
            if (settingsItemVisit == 1) return 1;
            if (settingsItemVisit == 2) return 2;
            return 5;
        case SCREEN_ADV_DRIVE_PROFILES:
            if (settingsItemVisit == 0) {
                return UI_TABBED_MENU_ACTION_TAB_BASE + 1;
            }
            if (settingsItemVisit == 1) {
                return UI_TABBED_MENU_ACTION_TAB_BASE + 2;
            }
            if (settingsItemVisit == 2) return 0;
            if (settingsItemVisit == 3) return 3;
            return 2;
        case SCREEN_TX_THEME_SETTINGS:
            return settingsItemVisit == 0
                ? UI_THEME_ACTION_MODE_BASE + 1
                : UI_THEME_ACTION_ACCENT_BASE + UI_ACCENT_PURPLE;
        case SCREEN_TX_ABOUT:
            return settingsItemVisit == 0 ? 0 : 1;
        case SCREEN_TX_FEEDBACK_SETTINGS: return 1;
        case SCREEN_MODEL_TIMER_SETTINGS: return 1;
        case SCREEN_RX_POWER_SETTINGS: return 3;
        case SCREEN_TELEMETRY: return 4;
        default: return 0;
    }
}

int calibrationChannelAction() {
    ModelConfig model;
    uint8_t modelIndex = 1;
    if (!SharedState_getActiveModel(model, modelIndex, 0)) return -1;
    const RadioControlSettings controls =
        ModelManager_getRadioControlSettings();
    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        const int8_t slot =
            RadioInputMap_sourceToSlot(model.channels[channel].source);
        if (slot < 0 || slot >= RADIO_INPUT_SLOT_COUNT) continue;
        const RadioInputSlotSettings &input = controls.inputs[slot];
        const bool analog = input.gpio >= 0 &&
            RadioInputMap_isAnalog(input.function) &&
            RadioInputMap_isAnalogCapableGpio(input.gpio);
        const bool digital3Pos = input.gpio >= 0 &&
            input.secondaryGpio >= 0 &&
            RadioInputMap_usesSecondaryGpio(input.function);
        if (analog || digital3Pos) {
            return UI_INPUT_MAP_ACTION_CHANNEL_BASE + channel;
        }
    }
    return -1;
}

uint8_t settingsItemVisitCount(uint8_t category, int item) {
    if (category == SETTINGS_DOMAIN_MODEL && item == 9) return 4;
    if (category == SETTINGS_DOMAIN_MODEL && item == 10) return 5;
    if (category == SETTINGS_DOMAIN_RADIO && item == 6) return 2;
    return 1;
}

lv_obj_t *findScrollable(lv_obj_t *object) {
    if (object == nullptr) return nullptr;
    if (lv_obj_has_flag(object, LV_OBJ_FLAG_SCROLLABLE) &&
        (lv_obj_get_scroll_bottom(object) > 0 ||
         lv_obj_get_scroll_top(object) > 0)) {
        return object;
    }
    const uint32_t children = lv_obj_get_child_count(object);
    for (uint32_t index = 0; index < children; index++) {
        lv_obj_t *found = findScrollable(lv_obj_get_child(object, index));
        if (found != nullptr) return found;
    }
    return nullptr;
}

void stressScrollableView(uint32_t now) {
    if (now - lastScrollEventMs < SCROLL_EVENT_PERIOD_MS) return;
    lastScrollEventMs = now;
    lv_obj_t *scrollable = findScrollable(lv_screen_active());
    if (scrollable == nullptr) return;
    const int32_t top = lv_obj_get_scroll_top(scrollable);
    const int32_t bottom = lv_obj_get_scroll_bottom(scrollable);
    if (scrollDown && bottom <= 0) scrollDown = false;
    if (!scrollDown && top <= 0) scrollDown = true;
    lv_obj_scroll_by(scrollable, 0, scrollDown ? -7 : 7, LV_ANIM_OFF);
}

void driveSettingsScript(UiScreen screen) {
    if (screen == SCREEN_DASHBOARD) {
        MenuManager_injectTestTouch(UI_GLOBAL_ACTION_DASHBOARD_SETTINGS);
        return;
    }
    if (screen == SCREEN_SETTINGS_ROOT) {
        MenuManager_injectTestTouch(
            UI_SETTINGS_ACTION_CATEGORY_BASE + settingsCategory);
        return;
    }

    const UiScreen categoryScreen = settingsScreen(settingsCategory);
    if (screen == categoryScreen) {
        if (settingsItemActive) {
            settingsItemActive = false;
            settingsItemVisit++;
            if (settingsItemVisit >=
                settingsItemVisitCount(settingsCategory, settingsItem)) {
                settingsItem++;
                settingsItemVisit = 0;
            }
        }
        const int count = MenuScreenDispatcher_itemCount(categoryScreen);
        if (settingsItem >= count) {
            settingsItem = 0;
            settingsItemVisit = 0;
            settingsCategory++;
            if (settingsCategory >= SETTINGS_DOMAIN_COUNT) {
                scriptRoute = SCRIPT_MODEL;
                MenuManager_injectTestTouch(UI_GLOBAL_ACTION_BACK);
                DEBUG_PRINTLN("[SOAK] Settings screen sweep complete");
            } else {
                MenuManager_injectTestTouch(
                    UI_SETTINGS_ACTION_CATEGORY_BASE + settingsCategory);
            }
            return;
        }
        DEBUG_PRINTF(
            "[SOAK] Open settings category=%u item=%d/%d visit=%u/%u\n",
            settingsCategory,
            settingsItem,
            count,
            settingsItemVisit + 1,
            settingsItemVisitCount(settingsCategory, settingsItem));
        settingsItemActive = true;
        editorStep = 0;
        MenuManager_injectTestTouch(settingsItem);
        return;
    }

    // Open one mapped calibration page without capturing or saving values. This validates the touch layout and
    // Refresh live input without changing calibration.
    if (screen == SCREEN_BASIC_INPUT_EDIT) {
        if (editorStep == 0) {
            const int channelAction = calibrationChannelAction();
            if (channelAction >= 0) {
                editorStep = 1;
                MenuManager_injectTestTouch(channelAction);
                return;
            }
        } else if (editorStep == 1) {
            editorStep = 2;
            MenuManager_injectTestTouch(UI_INPUT_MAP_ACTION_CALIBRATE);
            return;
        }
    }

    // Exercise one child layer where doing so cannot acknowledge a destructive
    // action, then unwind through the normal Back path to the category list.
    if (editorStep == 0 && !unsafeToActivateFirstItem(screen)) {
        editorStep = 1;
        MenuManager_injectTestTouch(safeChildAction(screen));
    } else {
        editorStep++;
        MenuManager_injectTestTouch(UI_GLOBAL_ACTION_BACK);
    }
}

void driveModelScript(UiScreen screen) {
    if (screen == SCREEN_DASHBOARD) {
        MenuManager_injectTestTouch(UI_GLOBAL_ACTION_DASHBOARD_MODEL);
        return;
    }
    if (screen == SCREEN_MODEL_SELECT) {
        if (modelActionStep >=
            sizeof(MODEL_ACTIONS_TO_VISIT) / sizeof(MODEL_ACTIONS_TO_VISIT[0])) {
            scriptRoute = SCRIPT_DASHBOARD;
            modelActionsExpanded = false;
            MenuManager_injectTestTouch(UI_GLOBAL_ACTION_BACK);
            DEBUG_PRINTLN("[SOAK] Model UI sweep complete");
        } else if (!modelActionsExpanded) {
            modelActionsExpanded = true;
            MenuManager_injectTestTouch(0);
        } else {
            const int action = MODEL_ACTIONS_TO_VISIT[modelActionStep++];
            DEBUG_PRINTF("[SOAK] Open model action=%d\n", action);
            MenuManager_injectTestTouch(action);
        }
        return;
    }
    if (screen == SCREEN_MODEL_CONFIRM) {
        MenuManager_injectTestTouch(UI_GLOBAL_ACTION_DIALOG_CANCEL);
        return;
    }
    MenuManager_injectTestTouch(UI_GLOBAL_ACTION_BACK);
}

void driveDashboardScript(UiScreen screen) {
    if (screen != SCREEN_DASHBOARD) {
        if (!unsafeToActivateFirstItem(screen) && editorStep == 0) {
            editorStep = 1;
            MenuManager_injectTestTouch(safeChildAction(screen));
        } else {
            MenuManager_injectTestTouch(UI_GLOBAL_ACTION_BACK);
        }
        return;
    }
    editorStep = 0;
    if (dashboardActionStep >=
        sizeof(DASHBOARD_ACTIONS_TO_VISIT) /
            sizeof(DASHBOARD_ACTIONS_TO_VISIT[0])) {
        restoreUserState();
        scriptRoute = SCRIPT_STRESS;
        DEBUG_PRINTLN("[SOAK] Dashboard shortcut sweep complete; stress loop active");
        return;
    }
    const int action = DASHBOARD_ACTIONS_TO_VISIT[dashboardActionStep++];
    DEBUG_PRINTF("[SOAK] Open dashboard action=%d\n", action);
    MenuManager_injectTestTouch(action);
}

void driveStressScript(UiScreen screen) {
    // Repeat high-cost rendering and scrolling paths indefinitely. The item
    // selection is repeatable so a failing soak can be reproduced.
    if (screen == SCREEN_DASHBOARD) {
        MenuManager_injectTestTouch(UI_GLOBAL_ACTION_DASHBOARD_SETTINGS);
        return;
    }
    if (screen == SCREEN_SETTINGS_ROOT) {
        MenuManager_injectTestTouch(
            UI_SETTINGS_ACTION_CATEGORY_BASE +
                (stressStep % SETTINGS_DOMAIN_COUNT));
        return;
    }
    if (isSettingsCategoryScreen(screen)) {
        if (stressItemActive) {
            stressItemActive = false;
            stressStep++;
            MenuManager_injectTestTouch(UI_GLOBAL_ACTION_BACK);
            return;
        }
        const int count = MenuScreenDispatcher_itemCount(screen);
        if (count > 0) {
            const int item = (int)((stressStep * 5UL + 3UL) % (uint32_t)count);
            stressItemActive = true;
            MenuManager_injectTestTouch(item);
        } else {
            MenuManager_injectTestTouch(UI_GLOBAL_ACTION_BACK);
        }
        return;
    }
    MenuManager_injectTestTouch(UI_GLOBAL_ACTION_BACK);
}

void driveScript(UiScreen screen, uint32_t now) {
    stressScrollableView(now);
    if ((int32_t)(now - scriptPauseUntilMs) < 0) return;
    if (now - lastScriptEventMs < SCRIPT_EVENT_PERIOD_MS) return;
    lastScriptEventMs = now;

    if (UiNotificationView_isVisible()) {
        MenuManager_injectTestNavigation(false, false, false, false, true);
        return;
    }
    if (isUpdateScreen(screen)) {
        SourceTxUpdater_stop();
        MenuManager_injectTestTouch(UI_GLOBAL_ACTION_BACK);
        return;
    }

    switch (scriptRoute) {
        case SCRIPT_SETTINGS: driveSettingsScript(screen); break;
        case SCRIPT_MODEL: driveModelScript(screen); break;
        case SCRIPT_DASHBOARD: driveDashboardScript(screen); break;
        case SCRIPT_STRESS: driveStressScript(screen); break;
    }
}

void noteScreen(UiScreen screen, uint32_t now) {
    const int index = (int)screen;
    if (index >= 0 && index < SCREEN_COUNT && !seenScreens[index]) {
        seenScreens[index] = true;
        seenScreenCount++;
        DEBUG_PRINTF(
            "[SOAK] First visit screen=%d coverage=%u/%d\n",
            index, seenScreenCount, SCREEN_COUNT);
    }
    if (screen != lastScreen) {
        lastScreen = screen;
        screenEnteredMs = now;
    }
}

void logHealth(uint32_t now) {
    lv_mem_monitor_t lvgl;
    lv_mem_monitor(&lvgl);
    const RuntimeSupervisorSnapshot runtime = RuntimeSupervisor_snapshot();
    const uint32_t objectCount = countObjects(lv_screen_active()) +
        countObjects(lv_layer_top());
    if (objectCount > objectHighWater) objectHighWater = objectCount;

    // Lazy views legitimately increase the object tree early in the pass.
    // Establish the leak baseline only after ten minutes of navigation.
    if (stableObjectBaseline == 0 && now - startedMs >= 600000UL) {
        stableObjectBaseline = objectCount;
        stableBaselineAtMs = now;
    }
    const uint32_t freeHeap = ESP.getFreeHeap();
    const uint32_t largest = heap_caps_get_largest_free_block(
        MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const uint32_t nowUs = micros();
    const uint32_t elapsedUs = nowUs - lastCpuSampleUs;
    const configRUN_TIME_COUNTER_TYPE idleNow0 =
        ulTaskGetIdleRunTimeCounterForCore(0);
    const configRUN_TIME_COUNTER_TYPE idleNow1 =
        ulTaskGetIdleRunTimeCounterForCore(1);
    const uint32_t idleDelta0 = (uint32_t)(idleNow0 - lastIdleRuntime[0]);
    const uint32_t idleDelta1 = (uint32_t)(idleNow1 - lastIdleRuntime[1]);
    const uint8_t cpu0 = elapsedUs > idleDelta0
        ? (uint8_t)(((elapsedUs - idleDelta0) * 100ULL) / elapsedUs)
        : 0;
    const uint8_t cpu1 = elapsedUs > idleDelta1
        ? (uint8_t)(((elapsedUs - idleDelta1) * 100ULL) / elapsedUs)
        : 0;
    const uint32_t averageLoopUs = loopSamples > 0
        ? (uint32_t)(loopTotalUs / loopSamples)
        : 0;
    DEBUG_PRINTF(
        "[SOAK] up=%lus screen=%d seen=%u/%d heap=%lu min=%lu "
        "largest=%lu psram=%lu lvglFree=%lu frag=%u obj=%lu/%lu "
        "stack=%u deadlineMiss=%lu cpu=%u/%u loop=%lu/%luus\n",
        (unsigned long)(now / 1000UL),
        (int)MenuManager_currentScreen(),
        seenScreenCount,
        SCREEN_COUNT,
        (unsigned long)freeHeap,
        (unsigned long)ESP.getMinFreeHeap(),
        (unsigned long)largest,
        (unsigned long)ESP.getFreePsram(),
        (unsigned long)lvgl.free_size,
        lvgl.frag_pct,
        (unsigned long)objectCount,
        (unsigned long)objectHighWater,
        (unsigned)uxTaskGetStackHighWaterMark(nullptr),
        (unsigned long)runtime.recentDeadlineMisses,
        cpu0,
        cpu1,
        (unsigned long)averageLoopUs,
        (unsigned long)loopPeakUs);
    lastCpuSampleUs = nowUs;
    lastIdleRuntime[0] = idleNow0;
    lastIdleRuntime[1] = idleNow1;
    loopTotalUs = 0;
    loopPeakUs = 0;
    loopSamples = 0;

    if (heapBaseline != 0 && freeHeap + 16384UL < heapBaseline) {
        DEBUG_PRINTF(
            "[SOAK][WARN] Heap is %lu bytes below post-start baseline\n",
            (unsigned long)(heapBaseline - freeHeap));
    }
    if (lvgl.frag_pct >= 20) {
        DEBUG_PRINTF("[SOAK][WARN] LVGL fragmentation=%u%%\n", lvgl.frag_pct);
    }
    if (stableObjectBaseline != 0 &&
        now - stableBaselineAtMs >= 300000UL &&
        objectCount > stableObjectBaseline + 16) {
        DEBUG_PRINTF(
            "[SOAK][WARN] Object count grew %lu after stable baseline\n",
            (unsigned long)(objectCount - stableObjectBaseline));
    }
}

}  // namespace

void BurnInManager_prepareSafety() {
    SharedState_setSystemMode(SYSTEM_MODE_MAINTENANCE);
    RuntimeSafety_setFaultInhibit(true);
}

void BurnInManager_begin() {
    BurnInManager_prepareSafety();
    startedMs = millis();
    lastHealthLogMs = startedMs;
    lastSafetyMs = startedMs;
    lastScreen = MenuManager_currentScreen();
    screenEnteredMs = startedMs;
    lastCpuSampleUs = micros();
    lastIdleRuntime[0] = ulTaskGetIdleRunTimeCounterForCore(0);
    lastIdleRuntime[1] = ulTaskGetIdleRunTimeCounterForCore(1);
    lastLoopUs = lastCpuSampleUs;
    captureUserState();
    heapBaseline = ESP.getFreeHeap();
    DEBUG_PRINTF(
        "[SOAK] Guarded HIL started; CRSF TX inhibited, heap=%lu\n",
        (unsigned long)heapBaseline);
}

void BurnInManager_update() {
    const uint32_t now = millis();
    const uint32_t loopUs = micros();
    const uint32_t loopElapsedUs = loopUs - lastLoopUs;
    lastLoopUs = loopUs;
    loopTotalUs += loopElapsedUs;
    loopSamples++;
    if (loopElapsedUs > loopPeakUs) loopPeakUs = loopElapsedUs;
    if (now - lastSafetyMs >= SAFETY_REASSERT_MS) {
        lastSafetyMs = now;
        BurnInManager_prepareSafety();
    }
    // Replay startup self-tests once after the soak logger is ready.
    if (!deferredChecksRun && now - startedMs >= 5000UL) {
        deferredChecksRun = true;
        const bool selfTestOk = FirmwareSelfTest_run();
        DEBUG_PRINTF(
            "[SOAK] Deferred firmware self-test %s\n",
            selfTestOk ? "PASS" : "FAIL");
        exerciseModelCatalog();
    }
    const UiScreen screen = MenuManager_currentScreen();
    noteScreen(screen, now);
    if (now - lastDashboardRebuildMs >= DASHBOARD_REBUILD_PERIOD_MS) {
        lastDashboardRebuildMs = now;
        UiDashboardTouchView_reload();
        DEBUG_PRINTLN("[SOAK] Rebuilt dashboard touch controls");
    }
    driveScript(screen, now);
    const uint32_t screenAge = now - screenEnteredMs;
    if (isUpdateScreen(screen) && screenAge >= UPDATE_ESCAPE_MS) {
        SourceTxUpdater_stop();
        MenuManager_injectTestTouch(UI_GLOBAL_ACTION_BACK);
        screenEnteredMs = now;
        DEBUG_PRINTLN("[SOAK] Escaping update workflow before network/install");
    } else if (screenAge >= SCREEN_ESCAPE_MS) {
        MenuManager_injectTestTouch(UI_GLOBAL_ACTION_BACK);
        screenEnteredMs = now;
        DEBUG_PRINTF("[SOAK] Escaping long-lived screen=%d\n", (int)screen);
    }

    if (now - lastHealthLogMs >= HEALTH_LOG_PERIOD_MS) {
        lastHealthLogMs = now;
        logHealth(now);
    }
}

#endif
