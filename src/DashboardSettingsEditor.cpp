#include "DashboardSettingsEditor.h"

#include <stdio.h>
#include <string.h>

#include "Config.h"
#include "DashboardLayoutStore.h"
#include "DashboardLayoutPresets.h"
#include "DashboardLayoutValidation.h"
#include "DashboardConfigUtils.h"
#include "DashboardWidgetRegistry.h"
#include "DashboardWidgetRuntime.h"
#include "ModelManager.h"
#include "SharedState.h"
#include "UiGlobalActions.h"
#include "UiManager.h"
#include "UiMenuView.h"
#include "UiTabbedMenuView.h"

namespace {

constexpr uint8_t FUNCTION_COUNT = 43;
constexpr uint8_t FUNCTION_CATEGORY_COUNT = 5;
constexpr int SHORTCUT_ACTION_BASE = 11300;
constexpr int OPTION_SIZE_BASE = 11600;
constexpr int OPTION_STYLE_BASE = 11610;
constexpr int OPTION_ACTION_BASE = 11620;
constexpr int OPTION_CHANNELS_BASE = 11660;
constexpr int OPTION_SINGLE_CHANNEL_BASE = 11670;
constexpr int EXIT_ACTION_BASE = 11700;
constexpr uint8_t HORIZONTAL_GUTTER = 3;
constexpr uint8_t VERTICAL_GUTTER = 2;
constexpr uint8_t LAYOUT_MARGIN_LEFT = 4;
constexpr uint8_t LAYOUT_MARGIN_RIGHT = 4;
constexpr uint8_t LAYOUT_MARGIN_TOP = 2;
constexpr uint8_t LAYOUT_MARGIN_BOTTOM = 0;
constexpr uint32_t PACKING_ATTEMPT_LIMIT = 50000;

enum BuilderFunction : uint8_t {
    FUNCTION_MODEL = 0,
    FUNCTION_BATTERY,
    FUNCTION_SIGNAL,
    FUNCTION_TX_MODULE,
    FUNCTION_TIMER_1,
    FUNCTION_TIMER_2,
    FUNCTION_GPS_SPEED,
    FUNCTION_MAX_SPEED,
    FUNCTION_VEHICLE_BATTERY,
    FUNCTION_LINK_QUALITY,
    FUNCTION_TEMPERATURE,
    FUNCTION_RPM,
    FUNCTION_CURRENT,
    FUNCTION_CAPACITY,
    FUNCTION_BEST_LAP,
    FUNCTION_STEERING,
    FUNCTION_THROTTLE,
    FUNCTION_CHANNELS_4,
    FUNCTION_CHANNELS_6,
    FUNCTION_CHANNELS_8,
    FUNCTION_CHANNELS_12,
    FUNCTION_RECEIVER_STATUS,
    FUNCTION_TX_BATTERY_PERCENT,
    FUNCTION_RX_BATTERY_PERCENT,
    FUNCTION_CURRENT_LAP,
    FUNCTION_LAP_COUNT,
    FUNCTION_TRIP_DISTANCE,
    FUNCTION_ZERO_TO_50,
    FUNCTION_ZERO_TO_100,
    FUNCTION_SESSION_DURATION,
    FUNCTION_RSSI,
    FUNCTION_SNR,
    FUNCTION_PACKET_RATE,
    FUNCTION_RF_POWER,
    FUNCTION_DRIVE_MODE,
    FUNCTION_ABS_STATE,
    FUNCTION_4WS_MODE,
    FUNCTION_THROTTLE_HOLD,
    FUNCTION_ARM_STATE,
    FUNCTION_DIGITAL_TRIM,
    FUNCTION_OUTPUT_CHANNEL,
    FUNCTION_GPS_FIX,
    FUNCTION_SHORTCUT
};

enum FunctionCategory : uint8_t {
    CATEGORY_MODEL = 0,
    CATEGORY_TIMERS,
    CATEGORY_TELEMETRY,
    CATEGORY_CONTROLS,
    CATEGORY_CHANNELS
};

enum ExitChoice : uint8_t {
    EXIT_SAVE = 0,
    EXIT_DISCARD,
    EXIT_UNDO,
    EXIT_CONTINUE
};

DashboardSettingsEditor_NavigateFn navigateFn = nullptr;
DashboardSettingsEditor_RedrawFn redrawFn = nullptr;
uint8_t modelIndex = 1;
ModelConfig workingModel;
DashboardLayoutSchema1 storedLayout;
DashboardLayoutSchema1 workingLayout;
uint8_t selectedDashboard = DASHBOARD_CLASSIC_PAGE_INDEX;
uint8_t selectedWidget = 0;
int selectedRow = 0;
bool layoutDirty = false;
bool shortcutsDirty = false;
bool exitPromptVisible = false;
DashboardLayoutSchema1 undoLayout;
bool undoAvailable = false;
uint8_t dashboardRows[DASHBOARD_MAX_PAGES] = {0};
uint8_t dashboardRowCount = 0;
uint8_t selectedFunctionCategory = CATEGORY_MODEL;
uint8_t functionRows[FUNCTION_COUNT] = {0};
uint8_t functionRowCount = 0;

const char *const SHORTCUT_OPTIONS =
    "Trim / Subtrim\nServo View\nRate & Expo\nMixers\nModel Select\n"
    "Channel Monitor\nTelemetry\nSpeed Run\nLap Timer\nTimers\n"
    "ELRS / Receiver\nAll Settings\nEndpoints\nThrottle Hold\n"
    "Drive Modes\nBrake ABS\n4-Wheel Steering\nFailsafe\n"
    "Control Assignments\nReceiver Battery\nTelemetry Sensors\n"
    "Telemetry Alerts\nControl Setup\nHome Screen Editor\nReverse\n"
    "Throttle Curve\nSteering Speed\nThrottle Speed\nDual ESC\n"
    "Throttle Punch\nIdle-Up / Engine Cut\nNeutral Drag Brake\n"
    "Speed Steering\nBrake Bias\nWinch / Aux Lights\nCruise Control\n"
    "Thermal Protection\nGyro Gain\nCustom Alarms\nCenter Dead Zone\n"
    "Display\nSound & Vibration\nLED Indicator\nDate & Time\nTheme\n"
    "Transmitter Battery\nModel Transfer\nInformation\nFirmware Update";

const char *const WIDGET_SIZE_OPTIONS = "SMALL\nMEDIUM\nLARGE";
const char *const WIDGET_STYLE_OPTIONS =
    "THEME DEFAULT\nNEUTRAL\nACCENT\nWARNING";
const char *const WIDGET_ACTION_OPTIONS =
    "NONE\nMODEL SELECT\nTRIM / SUBTRIM\nSERVO VIEW\nRATE / EXPO\n"
    "MIXERS\nCHANNEL MONITOR\nTELEMETRY\nSPEED RUN\nLAP TIMER\n"
    "TIMERS\nELRS / RECEIVER\nSETTINGS\nTIMER 1\nTIMER 2\nRX POWER\n"
    "ENDPOINTS\nTHROTTLE HOLD\nDRIVE MODES\nBRAKE ABS\n4WS\nFAILSAFE\n"
    "CONTROL ASSIGNMENTS\nTELEMETRY SENSORS\nTELEMETRY ALERTS\n"
    "CONTROL SETUP\nHOME SCREEN EDITOR\nTX BATTERY";
const char *const CHANNEL_COUNT_OPTIONS = "4\n6\n8\n12";
const char *const SINGLE_CHANNEL_OPTIONS =
    "CH1\nCH2\nCH3\nCH4\nCH5\nCH6\nCH7\nCH8\n"
    "CH9\nCH10\nCH11\nCH12\nCH13\nCH14\nCH15\nCH16";

const char *const FUNCTION_LABELS[FUNCTION_COUNT] = {
    "MODEL",
    "BATTERY SUMMARY",
    "SIGNAL SUMMARY",
    "TX MODULE",
    "TIMER 1",
    "TIMER 2",
    "GPS SPEED",
    "MAXIMUM SPEED",
    "VEHICLE BATTERY",
    "LINK QUALITY",
    "TEMPERATURE",
    "MOTOR RPM",
    "CURRENT",
    "CAPACITY USED",
    "BEST LAP",
    "STEERING",
    "THROTTLE",
    "CHANNELS (4)",
    "CHANNELS (6)",
    "CHANNELS (8)",
    "CHANNELS (12)",
    "RECEIVER STATUS",
    "TX BATTERY %",
    "RX BATTERY %",
    "CURRENT LAP",
    "LAP COUNT",
    "TRIP DISTANCE",
    "0-50 TIME",
    "0-100 TIME",
    "SESSION TIME",
    "RSSI",
    "SNR",
    "PACKET RATE",
    "RF POWER",
    "DRIVE MODE",
    "ABS STATE",
    "4WS MODE",
    "THROTTLE HOLD",
    "ARM / ENGINE CUT",
    "DIGITAL TRIM",
    "OUTPUT CHANNEL",
    "GPS FIX",
    "SHORTCUT BUTTON"
};

const char *const FUNCTION_CATEGORY_LABELS[FUNCTION_CATEGORY_COUNT] = {
    "MODEL / SYSTEM",
    "TIMERS / LAPS",
    "TELEMETRY",
    "CONTROLS",
    "CHANNEL MONITOR"
};

void moveColumn(
    uint8_t widgetIndex,
    uint8_t x,
    uint8_t y,
    bool finished
);
bool saveShortcuts(bool showToast = true);
void showExitOverlay();

void navigate(UiScreen destination) {
    if (navigateFn != nullptr) navigateFn(destination);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

uint8_t clampDashboard(uint8_t index) {
    return DashboardLayout_isPageEnabled(workingLayout, index)
        ? index : DASHBOARD_CLASSIC_PAGE_INDEX;
}

void rebuildDashboardRows() {
    dashboardRowCount = 0;
    for (uint8_t index = 0; index < DASHBOARD_MAX_PAGES; index++) {
        if (DashboardLayout_isPageEnabled(workingLayout, index)) {
            dashboardRows[dashboardRowCount++] = index;
        }
    }
}

int rowForDashboard(uint8_t dashboardIndex) {
    rebuildDashboardRows();
    for (uint8_t row = 0; row < dashboardRowCount; row++) {
        if (dashboardRows[row] == dashboardIndex) return row;
    }
    return 0;
}

void loadWorkingModel() {
    uint8_t activeIndex = modelIndex;
    if (!SharedState_getActiveModel(workingModel, activeIndex, 0) ||
        activeIndex != modelIndex) {
        ModelManager_loadModelFromStorage(modelIndex, workingModel);
    }
}

void loadLayouts() {
    if (!DashboardLayoutStore_load(storedLayout)) {
        DashboardLayout_makeClassic(storedLayout);
    }
    workingLayout = storedLayout;
    layoutDirty = false;
    undoAvailable = false;
    selectedDashboard = clampDashboard(workingModel.dashboard.activeDashboard);
}

bool selectForModel(uint8_t dashboardIndex, bool showToast = true) {
    if (!DashboardLayout_isPageEnabled(workingLayout, dashboardIndex)) {
        return false;
    }
    if (workingModel.dashboard.activeDashboard == dashboardIndex) {
        if (showToast) {
            UiManager_showRuntimeToast(
                "DASHBOARD ACTIVE",
                workingLayout.pages[dashboardIndex].title
            );
        }
        return true;
    }

    ModelConfig candidate = workingModel;
    candidate.dashboard.activeDashboard = dashboardIndex;
    if (!ModelManager_commitActiveModel(
            modelIndex, candidate, ACTIVE_MODEL_COMMIT_LIVE_TUNING)) {
        UiManager_showRuntimeToast(
            "DASHBOARD NOT SAVED",
            "MODEL SETTINGS COULD NOT BE WRITTEN"
        );
        return false;
    }
    workingModel = candidate;
    shortcutsDirty = false;
    UiManager_setDashboardConfiguration(workingModel.dashboard);
    if (showToast) {
        UiManager_showRuntimeToast(
            "DASHBOARD SELECTED",
            workingLayout.pages[dashboardIndex].title
        );
    }
    return true;
}

bool saveLayout() {
    DashboardLayoutSchema1 candidate = workingLayout;
    if (DashboardLayout_validateAndRepair(candidate) ==
        DASHBOARD_LAYOUT_UNSUPPORTED_SCHEMA) {
        UiManager_showRuntimeToast(
            "DASHBOARD NOT SAVED", "LAYOUT FORMAT IS NOT SUPPORTED");
        return false;
    }
    if (!DashboardLayoutStore_save(candidate)) {
        UiManager_showRuntimeToast(
            "DASHBOARD NOT SAVED", "STORAGE WRITE FAILED");
        return false;
    }
    workingLayout = candidate;
    storedLayout = candidate;
    layoutDirty = false;
    undoAvailable = false;
    UiManager_showRuntimeToast("DASHBOARD SAVED", "LAYOUT UPDATED");
    return true;
}

int dashboardTabCount() {
    rebuildDashboardRows();
    return dashboardRowCount +
        (DashboardLayout_customCount(workingLayout) <
            DASHBOARD_MAX_CUSTOM_PAGES ? 1 : 0);
}

int homeRowCount() {
    return selectedDashboard == DASHBOARD_CLASSIC_PAGE_INDEX ? 5 : 9;
}

int shortcutRowStart() {
    return selectedDashboard == DASHBOARD_CLASSIC_PAGE_INDEX ? 0 : 4;
}

void showHomeScreenSettings() {
    static const char *tabs[DASHBOARD_MAX_PAGES + 1];
    static const char *const classicItems[] = {
        "SHORTCUT 1",
        "SHORTCUT 2",
        "SHORTCUT 3",
        "SHORTCUT 4",
        LV_SYMBOL_REFRESH " RESET SHORTCUTS"
    };
    static const char *const customItems[] = {
        "EDIT DASHBOARD", "APPLY PRESET",
        "RESET TO CLASSIC", "DELETE DASHBOARD",
        "SHORTCUT 1", "SHORTCUT 2", "SHORTCUT 3", "SHORTCUT 4",
        LV_SYMBOL_REFRESH " RESET SHORTCUTS"
    };
    const int tabCount = dashboardTabCount();
    for (uint8_t row = 0; row < dashboardRowCount; row++) {
        tabs[row] = workingLayout.pages[dashboardRows[row]].title;
    }
    if (tabCount > dashboardRowCount) tabs[dashboardRowCount] = "+ NEW";

    const bool custom = selectedDashboard != DASHBOARD_CLASSIC_PAGE_INDEX;
    const int itemCount = homeRowCount();
    if (selectedRow < 0 || selectedRow >= itemCount) selectedRow = 0;
    UiInlineDropdownSpec dropdowns[4];
    const int shortcutStart = shortcutRowStart();
    for (uint8_t index = 0; index < 4; index++) {
        dropdowns[index] = {
            shortcutStart + index,
            SHORTCUT_OPTIONS,
            (int)workingModel.dashboard.shortcuts[index],
            SHORTCUT_ACTION_BASE + index * DASHBOARD_SHORTCUT_COUNT,
            190
        };
    }
    UiManager_showTabbedMenuWithDropdowns(
        "HOME SCREEN & BOTTOM BAR",
        tabs,
        tabCount,
        rowForDashboard(selectedDashboard),
        rowForDashboard(clampDashboard(
            workingModel.dashboard.activeDashboard)),
        custom ? customItems : classicItems,
        itemCount,
        selectedRow,
        custom ? "TAB SELECTS DASHBOARD / LAYOUT SHARED" :
            "TAB SELECTS DASHBOARD / SHORTCUTS SAVED WITH MODEL",
        dropdowns,
        4
    );
}

void showPresetPicker() {
    static const char *items[DASHBOARD_PRESET_CUSTOM];
    for (uint8_t preset = DASHBOARD_PRESET_CLASSIC;
         preset < DASHBOARD_PRESET_CUSTOM; preset++) {
        items[preset] = DashboardLayout_presetLabel((DashboardPreset)preset);
    }
    if (selectedRow < 0 || selectedRow >= DASHBOARD_PRESET_CUSTOM) {
        selectedRow = 0;
    }
    UiManager_showMenuList(
        "DASHBOARD PRESET",
        workingLayout.pages[selectedDashboard].title,
        items,
        DASHBOARD_PRESET_CUSTOM,
        selectedRow,
        "REVIEW THE PREVIEW BEFORE SAVING"
    );
    UiManager_setContextDone();
}

int widgetSizeOption(const DashboardWidget &widget) {
    const DashboardWidgetDefinition *definition =
        DashboardWidget_definition(widget.type);
    if (definition == nullptr) return 0;
    if (widget.width == definition->minimumWidth &&
        widget.height == definition->minimumHeight) return 0;
    if (widget.width == definition->maximumWidth &&
        widget.height == definition->maximumHeight) return 2;
    return 1;
}

int channelCountOption(uint8_t count) {
    if (count == 6) return 1;
    if (count == 8) return 2;
    if (count == 12) return 3;
    return 0;
}

void showColumnOptions() {
    const DashboardWidget &widget =
        workingLayout.pages[selectedDashboard].widgets[selectedWidget];
    const bool channels =
        widget.type == DASHBOARD_WIDGET_CHANNEL_MONITOR;
    const bool singleChannel =
        widget.source == DASHBOARD_SOURCE_OUTPUT_CHANNEL ||
        widget.source == DASHBOARD_SOURCE_DIGITAL_TRIM;
    const char *const rows[] = {
        "SIZE", "STYLE", "TAP ACTION",
        channels ? "VISIBLE CHANNELS" : "CHANNEL"
    };
    UiInlineDropdownSpec dropdowns[4] = {
        {0, WIDGET_SIZE_OPTIONS, widgetSizeOption(widget),
            OPTION_SIZE_BASE, 150},
        {1, WIDGET_STYLE_OPTIONS, (int)widget.style,
            OPTION_STYLE_BASE, 170},
        {2, WIDGET_ACTION_OPTIONS, (int)widget.action,
            OPTION_ACTION_BASE, 190},
        {3,
            channels ? CHANNEL_COUNT_OPTIONS : SINGLE_CHANNEL_OPTIONS,
            channels ? channelCountOption(widget.option) :
                (widget.option < CRSF_CHANNEL_COUNT ? widget.option : 0),
            channels ? OPTION_CHANNELS_BASE : OPTION_SINGLE_CHANNEL_BASE,
            120}
    };
    const int count = channels || singleChannel ? 4 : 3;
    if (selectedRow >= count) selectedRow = count - 1;
    UiManager_showMenuListWithDropdowns(
        "COLUMN OPTIONS",
        widget.title,
        rows,
        count,
        selectedRow,
        "OPTIONS APPLY TO THE SELECTED COLUMN",
        dropdowns,
        count
    );
    UiManager_setContextDone();
}

void showEditor() {
    DashboardPage &page = workingLayout.pages[selectedDashboard];
    if (page.widgetCount == 0) {
        workingLayout = storedLayout;
        selectedRow = 0;
        navigate(SCREEN_MODEL_DASHBOARD_SETTINGS);
        return;
    }
    if (selectedWidget >= page.widgetCount) selectedWidget = 0;
    UiManager_showDashboardBuilderPreview(
        workingLayout,
        selectedDashboard,
        workingModel.name,
        workingModel.vehicleDescription,
        workingModel.imageId,
        modelIndex,
        selectedWidget,
        page.widgetCount < DASHBOARD_MAX_WIDGETS_PER_PAGE,
        page.widgetCount > 1,
        true,
        true
    );
    DashboardWidgetRuntime_setMoveCallback(moveColumn);
    if (exitPromptVisible) showExitOverlay();
}

void rebuildFunctionRows() {
    functionRowCount = 0;
    for (uint8_t function = 0; function < FUNCTION_COUNT; function++) {
        bool include = false;
        if (selectedFunctionCategory == CATEGORY_MODEL) {
            include = function <= FUNCTION_TX_MODULE ||
                function == FUNCTION_RECEIVER_STATUS ||
                function == FUNCTION_TX_BATTERY_PERCENT ||
                function == FUNCTION_RX_BATTERY_PERCENT ||
                function == FUNCTION_DRIVE_MODE ||
                function == FUNCTION_ABS_STATE ||
                function == FUNCTION_4WS_MODE ||
                function == FUNCTION_THROTTLE_HOLD ||
                function == FUNCTION_ARM_STATE ||
                function == FUNCTION_SHORTCUT;
        } else if (selectedFunctionCategory == CATEGORY_TIMERS) {
            include = function == FUNCTION_TIMER_1 ||
                function == FUNCTION_TIMER_2 ||
                function == FUNCTION_BEST_LAP ||
                function == FUNCTION_CURRENT_LAP ||
                function == FUNCTION_LAP_COUNT ||
                function == FUNCTION_ZERO_TO_50 ||
                function == FUNCTION_ZERO_TO_100 ||
                function == FUNCTION_SESSION_DURATION;
        } else if (selectedFunctionCategory == CATEGORY_TELEMETRY) {
            include = function >= FUNCTION_GPS_SPEED &&
                function <= FUNCTION_CAPACITY;
            include = include || function == FUNCTION_TRIP_DISTANCE ||
                function == FUNCTION_RSSI ||
                function == FUNCTION_SNR ||
                function == FUNCTION_PACKET_RATE ||
                function == FUNCTION_RF_POWER ||
                function == FUNCTION_GPS_FIX;
        } else if (selectedFunctionCategory == CATEGORY_CONTROLS) {
            include = function == FUNCTION_STEERING ||
                function == FUNCTION_THROTTLE ||
                function == FUNCTION_DIGITAL_TRIM ||
                function == FUNCTION_OUTPUT_CHANNEL;
        } else if (selectedFunctionCategory == CATEGORY_CHANNELS) {
            include = function >= FUNCTION_CHANNELS_4 &&
                function <= FUNCTION_CHANNELS_12;
        }
        if (include) functionRows[functionRowCount++] = function;
    }
}

void showFunctionCategories() {
    if (selectedRow < 0 || selectedRow >= FUNCTION_CATEGORY_COUNT) {
        selectedRow = 0;
    }
    UiManager_showMenuList(
        "COLUMN FUNCTION",
        workingLayout.pages[selectedDashboard].widgets[selectedWidget].title,
        FUNCTION_CATEGORY_LABELS,
        FUNCTION_CATEGORY_COUNT,
        selectedRow,
        "CHOOSE A CATEGORY"
    );
    UiManager_setContextDone();
}

void showFunctionPicker() {
    rebuildFunctionRows();
    static const char *items[FUNCTION_COUNT];
    for (uint8_t row = 0; row < functionRowCount; row++) {
        items[row] = FUNCTION_LABELS[functionRows[row]];
    }
    if (selectedRow < 0 || selectedRow >= functionRowCount) selectedRow = 0;
    UiManager_showMenuList(
        FUNCTION_CATEGORY_LABELS[selectedFunctionCategory],
        workingLayout.pages[selectedDashboard].widgets[selectedWidget].title,
        items,
        functionRowCount,
        selectedRow,
        "CHOOSE WHAT THIS COLUMN SHOWS"
    );
    UiManager_setContextDone();
}

void showExitOverlay() {
    static const UiConfirmDialogAction actions[] = {
        {"SAVE CHANGES", EXIT_ACTION_BASE + EXIT_SAVE, true, false},
        {"DISCARD CHANGES", EXIT_ACTION_BASE + EXIT_DISCARD, false, true},
        {"UNDO LAST CHANGE", EXIT_ACTION_BASE + EXIT_UNDO, false, false},
        {"CONTINUE EDITING", EXIT_ACTION_BASE + EXIT_CONTINUE, false, false}
    };
    UiManager_showActionDialog(
        "UNSAVED DASHBOARD",
        "WHAT WOULD YOU LIKE TO DO?",
        actions,
        4,
        (uint8_t)constrain(selectedRow, 0, 3)
    );
}

void showResetConfirmation() {
    UiManager_showConfirmation(
        "RESET CUSTOM DASHBOARD",
        "REPLACE THIS SHARED CUSTOM LAYOUT WITH CLASSIC?",
        "RESET",
        true,
        true
    );
}

void showDeleteConfirmation() {
    UiManager_showConfirmation(
        "DELETE CUSTOM DASHBOARD",
        "DELETE THIS SHARED LAYOUT? MODELS USING IT RETURN TO CLASSIC.",
        "DELETE",
        true,
        true
    );
}

bool paddedOverlap(
    const DashboardWidget &left,
    const DashboardWidget &right
) {
    const int leftX2 = left.x + left.width;
    const int leftY2 = left.y + left.height;
    const int rightX2 = right.x + right.width;
    const int rightY2 = right.y + right.height;
    return left.x < rightX2 + HORIZONTAL_GUTTER &&
        leftX2 + HORIZONTAL_GUTTER > right.x &&
        left.y < rightY2 + VERTICAL_GUTTER &&
        leftY2 + VERTICAL_GUTTER > right.y;
}

bool fitsPage(
    const DashboardPage &page,
    const DashboardWidget &candidate,
    int ignoredIndex
) {
    if ((int)candidate.x + candidate.width > DASHBOARD_GRID_COLUMNS ||
        (int)candidate.y + candidate.height > DASHBOARD_GRID_ROWS) return false;
    for (uint8_t index = 0; index < page.widgetCount; index++) {
        if ((int)index == ignoredIndex) continue;
        if (paddedOverlap(candidate, page.widgets[index])) return false;
    }
    return true;
}

bool placeWidget(DashboardPage &page, DashboardWidget &candidate) {
    for (uint16_t y = 2;
         y + candidate.height <= DASHBOARD_GRID_ROWS;
         y++) {
        for (uint16_t x = 4;
             x + candidate.width <= DASHBOARD_GRID_COLUMNS;
             x++) {
            candidate.x = (uint8_t)x;
            candidate.y = (uint8_t)y;
            if (fitsPage(page, candidate, -1)) return true;
        }
    }
    return false;
}

int8_t nearestWidget(
    const DashboardPage &page,
    uint8_t movingIndex,
    const DashboardWidget &moving
) {
    const int centerX = moving.x + moving.width / 2;
    const int centerY = moving.y + moving.height / 2;
    int8_t nearest = -1;
    uint32_t nearestDistance = 0xFFFFFFFFU;
    for (uint8_t index = 0; index < page.widgetCount; index++) {
        if (index == movingIndex) continue;
        const DashboardWidget &target = page.widgets[index];
        const int dx = centerX - (target.x + target.width / 2);
        const int dy = centerY - (target.y + target.height / 2);
        const uint32_t distance = (uint32_t)(dx * dx + dy * dy);
        if (distance < nearestDistance) {
            nearestDistance = distance;
            nearest = (int8_t)index;
        }
    }
    return nearest;
}

bool addAnchor(
    uint8_t anchors[],
    uint8_t &count,
    uint8_t capacity,
    int value,
    int minimum,
    int maximum
) {
    if (value < minimum || value > maximum) return false;
    for (uint8_t index = 0; index < count; index++) {
        if (anchors[index] == value) return false;
    }
    if (count >= capacity) return false;
    anchors[count++] = (uint8_t)value;
    return true;
}

bool fitsPacked(
    const DashboardPage &page,
    const bool placed[DASHBOARD_MAX_WIDGETS_PER_PAGE],
    uint8_t widgetIndex,
    const DashboardWidget &candidate
) {
    if (candidate.x + candidate.width > DASHBOARD_GRID_COLUMNS ||
        candidate.y + candidate.height > DASHBOARD_GRID_ROWS) return false;
    for (uint8_t index = 0; index < page.widgetCount; index++) {
        if (index == widgetIndex || !placed[index]) continue;
        if (paddedOverlap(candidate, page.widgets[index])) return false;
    }
    return true;
}

bool packRemainingWidgets(
    DashboardPage &page,
    const uint8_t order[DASHBOARD_MAX_WIDGETS_PER_PAGE],
    uint8_t orderCount,
    uint8_t orderPosition,
    bool placed[DASHBOARD_MAX_WIDGETS_PER_PAGE],
    uint32_t &attempts,
    int8_t lastPlacedIndex
) {
    if (orderPosition >= orderCount) return true;
    if (attempts >= PACKING_ATTEMPT_LIMIT) return false;
    const uint8_t widgetIndex = order[orderPosition];
    const DashboardWidget original = page.widgets[widgetIndex];
    const int minimumX = original.width + LAYOUT_MARGIN_LEFT +
            LAYOUT_MARGIN_RIGHT <= DASHBOARD_GRID_COLUMNS
        ? LAYOUT_MARGIN_LEFT : 0;
    const int maximumX = DASHBOARD_GRID_COLUMNS - original.width -
        (minimumX == 0 ? 0 : LAYOUT_MARGIN_RIGHT);
    const int minimumY = original.height + LAYOUT_MARGIN_TOP +
            LAYOUT_MARGIN_BOTTOM <= DASHBOARD_GRID_ROWS
        ? LAYOUT_MARGIN_TOP : 0;
    const int maximumY = DASHBOARD_GRID_ROWS - original.height -
        (minimumY == 0 ? 0 : LAYOUT_MARGIN_BOTTOM);
    constexpr uint8_t ANCHOR_CAPACITY =
        3 + DASHBOARD_MAX_WIDGETS_PER_PAGE * 3;
    uint8_t xAnchors[ANCHOR_CAPACITY] = {0};
    uint8_t yAnchors[ANCHOR_CAPACITY] = {0};
    uint8_t xCount = 0;
    uint8_t yCount = 0;
    addAnchor(yAnchors, yCount, ANCHOR_CAPACITY,
        original.y, minimumY, maximumY);
    addAnchor(xAnchors, xCount, ANCHOR_CAPACITY,
        minimumX, minimumX, maximumX);
    addAnchor(xAnchors, xCount, ANCHOR_CAPACITY,
        maximumX, minimumX, maximumX);
    addAnchor(yAnchors, yCount, ANCHOR_CAPACITY,
        minimumY, minimumY, maximumY);
    addAnchor(yAnchors, yCount, ANCHOR_CAPACITY,
        maximumY, minimumY, maximumY);
    if (lastPlacedIndex >= 0 &&
        lastPlacedIndex < (int8_t)page.widgetCount) {
        const DashboardWidget &neighbor = page.widgets[lastPlacedIndex];
        addAnchor(xAnchors, xCount, ANCHOR_CAPACITY,
            neighbor.x + neighbor.width + HORIZONTAL_GUTTER,
            minimumX, maximumX);
        addAnchor(xAnchors, xCount, ANCHOR_CAPACITY,
            neighbor.x - original.width - HORIZONTAL_GUTTER,
            minimumX, maximumX);
        addAnchor(xAnchors, xCount, ANCHOR_CAPACITY,
            neighbor.x, minimumX, maximumX);
        addAnchor(yAnchors, yCount, ANCHOR_CAPACITY,
            neighbor.y + neighbor.height + VERTICAL_GUTTER,
            minimumY, maximumY);
        addAnchor(yAnchors, yCount, ANCHOR_CAPACITY,
            neighbor.y - original.height - VERTICAL_GUTTER,
            minimumY, maximumY);
        addAnchor(yAnchors, yCount, ANCHOR_CAPACITY,
            neighbor.y, minimumY, maximumY);
    }
    for (uint8_t index = 0; index < page.widgetCount; index++) {
        if (!placed[index] || index == (uint8_t)lastPlacedIndex) continue;
        const DashboardWidget &neighbor = page.widgets[index];
        addAnchor(xAnchors, xCount, ANCHOR_CAPACITY,
            neighbor.x, minimumX, maximumX);
        addAnchor(xAnchors, xCount, ANCHOR_CAPACITY,
            neighbor.x + neighbor.width + HORIZONTAL_GUTTER,
            minimumX, maximumX);
        addAnchor(xAnchors, xCount, ANCHOR_CAPACITY,
            neighbor.x - original.width - HORIZONTAL_GUTTER,
            minimumX, maximumX);
        addAnchor(yAnchors, yCount, ANCHOR_CAPACITY,
            neighbor.y, minimumY, maximumY);
        addAnchor(yAnchors, yCount, ANCHOR_CAPACITY,
            neighbor.y + neighbor.height + VERTICAL_GUTTER,
            minimumY, maximumY);
        addAnchor(yAnchors, yCount, ANCHOR_CAPACITY,
            neighbor.y - original.height - VERTICAL_GUTTER,
            minimumY, maximumY);
    }
    addAnchor(xAnchors, xCount, ANCHOR_CAPACITY,
        original.x, minimumX, maximumX);
    for (uint8_t yIndex = 0; yIndex < yCount; yIndex++) {
        for (uint8_t xIndex = 0; xIndex < xCount; xIndex++) {
            DashboardWidget candidate = original;
            candidate.x = xAnchors[xIndex];
            candidate.y = yAnchors[yIndex];
            attempts++;
            if (!fitsPacked(page, placed, widgetIndex, candidate)) continue;
            page.widgets[widgetIndex] = candidate;
            placed[widgetIndex] = true;
            if (packRemainingWidgets(page, order, orderCount,
                    orderPosition + 1, placed, attempts,
                    (int8_t)widgetIndex)) return true;
            placed[widgetIndex] = false;
        }
    }
    page.widgets[widgetIndex] = original;
    return false;
}

bool reflowAroundMovedWidget(
    const DashboardPage &source,
    uint8_t movingIndex,
    const DashboardWidget &moving,
    DashboardPage &result
) {
    result = source;
    result.widgets[movingIndex] = moving;
    bool placed[DASHBOARD_MAX_WIDGETS_PER_PAGE] = {false};
    placed[movingIndex] = true;
    uint8_t order[DASHBOARD_MAX_WIDGETS_PER_PAGE] = {0};
    uint8_t orderCount = 0;
    for (uint8_t index = 0; index < source.widgetCount; index++) {
        if (index != movingIndex) order[orderCount++] = index;
    }
    for (uint8_t left = 0; left < orderCount; left++) {
        for (uint8_t right = left + 1; right < orderCount; right++) {
            const DashboardWidget &a = source.widgets[order[left]];
            const DashboardWidget &b = source.widgets[order[right]];
            const uint32_t areaA = (uint32_t)a.width * a.height;
            const uint32_t areaB = (uint32_t)b.width * b.height;
            if (areaB > areaA) {
                const uint8_t temporary = order[left];
                order[left] = order[right];
                order[right] = temporary;
            }
        }
    }
    uint32_t attempts = 0;
    return packRemainingWidgets(
        result, order, orderCount, 0, placed, attempts,
        (int8_t)movingIndex);
}

void moveColumn(
    uint8_t widgetIndex,
    uint8_t x,
    uint8_t y,
    bool finished
) {
    if (!finished || selectedDashboard >= workingLayout.pageCount) return;
    DashboardPage &page = workingLayout.pages[selectedDashboard];
    if (widgetIndex >= page.widgetCount) return;
    selectedWidget = widgetIndex;
    const DashboardWidget current = page.widgets[widgetIndex];
    const int dx = (int)x - current.x;
    const int dy = (int)y - current.y;
    if (dx * dx + dy * dy <= 4) {
        redraw();
        return;
    }
    DashboardWidget dropped = current;
    dropped.x = x > DASHBOARD_GRID_COLUMNS - dropped.width
        ? DASHBOARD_GRID_COLUMNS - dropped.width : x;
    dropped.y = y > DASHBOARD_GRID_ROWS - dropped.height
        ? DASHBOARD_GRID_ROWS - dropped.height : y;
    const int8_t targetIndex = nearestWidget(page, widgetIndex, dropped);
    if (targetIndex < 0) {
        redraw();
        return;
    }
    const DashboardWidget &target = page.widgets[targetIndex];
    const uint8_t minimumX = dropped.width + LAYOUT_MARGIN_LEFT +
            LAYOUT_MARGIN_RIGHT <= DASHBOARD_GRID_COLUMNS
        ? LAYOUT_MARGIN_LEFT : 0;
    const uint8_t maximumX = DASHBOARD_GRID_COLUMNS - dropped.width -
        (minimumX == 0 ? 0 : LAYOUT_MARGIN_RIGHT);
    const uint8_t minimumY = dropped.height + LAYOUT_MARGIN_TOP +
            LAYOUT_MARGIN_BOTTOM <= DASHBOARD_GRID_ROWS
        ? LAYOUT_MARGIN_TOP : 0;
    const uint8_t maximumY = DASHBOARD_GRID_ROWS - dropped.height -
        (minimumY == 0 ? 0 : LAYOUT_MARGIN_BOTTOM);
    dropped.x = (uint8_t)constrain((int)target.x, minimumX, maximumX);
    dropped.y = (uint8_t)constrain((int)target.y, minimumY, maximumY);
    DashboardPage reflowed;
    if (!reflowAroundMovedWidget(page, widgetIndex, dropped, reflowed)) {
        UiManager_showRuntimeToast(
            "NO ROOM", "TRY A DIFFERENT COLUMN OR SHRINK ONE FIRST");
        redraw();
        return;
    }
    undoLayout = workingLayout;
    undoAvailable = true;
    page = reflowed;
    layoutDirty = true;
    redraw();
}

uint8_t nextWidgetId(const DashboardPage &page) {
    for (uint16_t candidate = 1; candidate < 256; candidate++) {
        bool used = false;
        for (uint8_t index = 0; index < page.widgetCount; index++) {
            if (page.widgets[index].id == candidate) {
                used = true;
                break;
            }
        }
        if (!used) return (uint8_t)candidate;
    }
    return 1;
}

void setTitle(DashboardWidget &widget, const char *title) {
    memset(widget.title, 0, sizeof(widget.title));
    if (title != nullptr) strncpy(widget.title, title, sizeof(widget.title) - 1);
}

DashboardDataSource sourceForFunction(BuilderFunction function) {
    switch (function) {
        case FUNCTION_GPS_SPEED: return DASHBOARD_SOURCE_GPS_SPEED;
        case FUNCTION_MAX_SPEED: return DASHBOARD_SOURCE_MAX_SPEED;
        case FUNCTION_VEHICLE_BATTERY:
            return DASHBOARD_SOURCE_VEHICLE_VOLTAGE;
        case FUNCTION_LINK_QUALITY: return DASHBOARD_SOURCE_LINK_QUALITY;
        case FUNCTION_TEMPERATURE: return DASHBOARD_SOURCE_TEMPERATURE;
        case FUNCTION_RPM: return DASHBOARD_SOURCE_RPM;
        case FUNCTION_CURRENT: return DASHBOARD_SOURCE_CURRENT;
        case FUNCTION_CAPACITY: return DASHBOARD_SOURCE_CAPACITY;
        case FUNCTION_BEST_LAP: return DASHBOARD_SOURCE_BEST_LAP;
        case FUNCTION_STEERING: return DASHBOARD_SOURCE_STEERING;
        case FUNCTION_THROTTLE: return DASHBOARD_SOURCE_THROTTLE;
        case FUNCTION_RECEIVER_STATUS: return DASHBOARD_SOURCE_RX_CONNECTION;
        case FUNCTION_TX_BATTERY_PERCENT:
            return DASHBOARD_SOURCE_TX_BATTERY_PERCENT;
        case FUNCTION_RX_BATTERY_PERCENT:
            return DASHBOARD_SOURCE_RX_BATTERY_PERCENT;
        case FUNCTION_CURRENT_LAP: return DASHBOARD_SOURCE_CURRENT_LAP;
        case FUNCTION_LAP_COUNT: return DASHBOARD_SOURCE_LAP_COUNT;
        case FUNCTION_TRIP_DISTANCE: return DASHBOARD_SOURCE_TRIP_DISTANCE;
        case FUNCTION_ZERO_TO_50: return DASHBOARD_SOURCE_ZERO_TO_50;
        case FUNCTION_ZERO_TO_100: return DASHBOARD_SOURCE_ZERO_TO_100;
        case FUNCTION_SESSION_DURATION:
            return DASHBOARD_SOURCE_SESSION_DURATION;
        case FUNCTION_RSSI: return DASHBOARD_SOURCE_RSSI;
        case FUNCTION_SNR: return DASHBOARD_SOURCE_SNR;
        case FUNCTION_PACKET_RATE: return DASHBOARD_SOURCE_PACKET_RATE;
        case FUNCTION_RF_POWER: return DASHBOARD_SOURCE_RF_POWER;
        case FUNCTION_DRIVE_MODE: return DASHBOARD_SOURCE_DRIVE_MODE;
        case FUNCTION_ABS_STATE: return DASHBOARD_SOURCE_ABS_STATE;
        case FUNCTION_4WS_MODE: return DASHBOARD_SOURCE_4WS_MODE;
        case FUNCTION_THROTTLE_HOLD: return DASHBOARD_SOURCE_THROTTLE_HOLD;
        case FUNCTION_ARM_STATE: return DASHBOARD_SOURCE_ARM_STATE;
        case FUNCTION_DIGITAL_TRIM: return DASHBOARD_SOURCE_DIGITAL_TRIM;
        case FUNCTION_OUTPUT_CHANNEL: return DASHBOARD_SOURCE_OUTPUT_CHANNEL;
        case FUNCTION_GPS_FIX: return DASHBOARD_SOURCE_GPS_FIX;
        default: return DASHBOARD_SOURCE_NONE;
    }
}

DashboardWidgetType widgetTypeForFunction(BuilderFunction function) {
    switch (function) {
        case FUNCTION_GPS_SPEED:
        case FUNCTION_VEHICLE_BATTERY:
        case FUNCTION_LINK_QUALITY:
            return DASHBOARD_WIDGET_GAUGE;
        case FUNCTION_RECEIVER_STATUS:
        case FUNCTION_DRIVE_MODE:
        case FUNCTION_ABS_STATE:
        case FUNCTION_4WS_MODE:
        case FUNCTION_THROTTLE_HOLD:
        case FUNCTION_ARM_STATE:
        case FUNCTION_GPS_FIX:
            return DASHBOARD_WIDGET_STATUS;
        case FUNCTION_CURRENT_LAP:
        case FUNCTION_BEST_LAP:
        case FUNCTION_ZERO_TO_50:
        case FUNCTION_ZERO_TO_100:
            return DASHBOARD_WIDGET_LAP;
        case FUNCTION_OUTPUT_CHANNEL:
            return DASHBOARD_WIDGET_CHANNEL;
        default:
            return DASHBOARD_WIDGET_VALUE;
    }
}

DashboardActionType actionForFunction(BuilderFunction function) {
    switch (function) {
        case FUNCTION_RECEIVER_STATUS:
        case FUNCTION_TX_MODULE:
        case FUNCTION_PACKET_RATE:
        case FUNCTION_RF_POWER:
            return DASHBOARD_ACTION_RECEIVER;
        case FUNCTION_TX_BATTERY_PERCENT: return DASHBOARD_ACTION_TX_POWER;
        case FUNCTION_RX_BATTERY_PERCENT:
        case FUNCTION_VEHICLE_BATTERY: return DASHBOARD_ACTION_RX_POWER;
        case FUNCTION_CURRENT_LAP:
        case FUNCTION_LAP_COUNT:
        case FUNCTION_BEST_LAP: return DASHBOARD_ACTION_LAP_TIMER;
        case FUNCTION_TRIP_DISTANCE:
        case FUNCTION_ZERO_TO_50:
        case FUNCTION_ZERO_TO_100:
        case FUNCTION_SESSION_DURATION:
        case FUNCTION_MAX_SPEED:
        case FUNCTION_GPS_SPEED: return DASHBOARD_ACTION_SPEED_RUN;
        case FUNCTION_DRIVE_MODE: return DASHBOARD_ACTION_DRIVE_MODES;
        case FUNCTION_ABS_STATE: return DASHBOARD_ACTION_ABS;
        case FUNCTION_4WS_MODE: return DASHBOARD_ACTION_4WS;
        case FUNCTION_THROTTLE_HOLD: return DASHBOARD_ACTION_THROTTLE_HOLD;
        case FUNCTION_DIGITAL_TRIM: return DASHBOARD_ACTION_TRIM;
        case FUNCTION_OUTPUT_CHANNEL: return DASHBOARD_ACTION_CHANNEL_MONITOR;
        case FUNCTION_LINK_QUALITY:
        case FUNCTION_RSSI:
        case FUNCTION_SNR:
        case FUNCTION_TEMPERATURE:
        case FUNCTION_RPM:
        case FUNCTION_CURRENT:
        case FUNCTION_CAPACITY:
        case FUNCTION_GPS_FIX: return DASHBOARD_ACTION_TELEMETRY;
        default: return DASHBOARD_ACTION_NONE;
    }
}

void configureFunction(DashboardWidget &widget, BuilderFunction function) {
    widget.source = DASHBOARD_SOURCE_NONE;
    widget.action = DASHBOARD_ACTION_NONE;
    widget.option = 0;
    widget.flags = DASHBOARD_WIDGET_FLAG_SHOW_UNIT;
    switch (function) {
        case FUNCTION_MODEL:
            widget.type = DASHBOARD_WIDGET_MODEL;
            widget.action = DASHBOARD_ACTION_MODEL_SELECT;
            setTitle(widget, "MODEL");
            break;
        case FUNCTION_BATTERY:
            widget.type = DASHBOARD_WIDGET_BATTERY_SUMMARY;
            widget.action = DASHBOARD_ACTION_RX_POWER;
            setTitle(widget, "BATTERY");
            break;
        case FUNCTION_SIGNAL:
            widget.type = DASHBOARD_WIDGET_SIGNAL_SUMMARY;
            widget.action = DASHBOARD_ACTION_TELEMETRY;
            setTitle(widget, "SIGNAL");
            break;
        case FUNCTION_TX_MODULE:
            widget.type = DASHBOARD_WIDGET_RF_SUMMARY;
            widget.action = DASHBOARD_ACTION_RECEIVER;
            setTitle(widget, "TX");
            break;
        case FUNCTION_TIMER_1:
        case FUNCTION_TIMER_2:
            widget.type = DASHBOARD_WIDGET_TIMER;
            widget.source = function == FUNCTION_TIMER_1
                ? DASHBOARD_SOURCE_TIMER_1 : DASHBOARD_SOURCE_TIMER_2;
            widget.action = function == FUNCTION_TIMER_1
                ? DASHBOARD_ACTION_TIMER_1 : DASHBOARD_ACTION_TIMER_2;
            setTitle(widget,
                function == FUNCTION_TIMER_1 ? "TIMER 1" : "TIMER 2");
            break;
        case FUNCTION_CHANNELS_4:
        case FUNCTION_CHANNELS_6:
        case FUNCTION_CHANNELS_8:
        case FUNCTION_CHANNELS_12:
            widget.type = DASHBOARD_WIDGET_CHANNEL_MONITOR;
            widget.action = DASHBOARD_ACTION_CHANNEL_MONITOR;
            widget.option = function == FUNCTION_CHANNELS_4 ? 4 :
                function == FUNCTION_CHANNELS_6 ? 6 :
                function == FUNCTION_CHANNELS_8 ? 8 : 12;
            widget.width = DashboardWidget_preferredChannelWidth(widget.option);
            widget.height = 52;
            setTitle(widget, "CHANNELS");
            break;
        case FUNCTION_SHORTCUT:
            widget.type = DASHBOARD_WIDGET_SHORTCUT;
            widget.action = DASHBOARD_ACTION_SETTINGS;
            widget.flags = DASHBOARD_WIDGET_FLAG_HIDE_TITLE |
                DASHBOARD_WIDGET_FLAG_LARGE_VALUE;
            widget.width = 56;
            widget.height = 29;
            setTitle(widget, "SETTINGS");
            break;
        default: {
            widget.type = widgetTypeForFunction(function);
            widget.source = sourceForFunction(function);
            widget.action = actionForFunction(function);
            setTitle(widget, FUNCTION_LABELS[function]);
            break;
        }
    }
}

bool fitsPlaced(
    const DashboardPage &page,
    const bool placed[DASHBOARD_MAX_WIDGETS_PER_PAGE],
    const DashboardWidget &candidate,
    int ignoredIndex
) {
    if ((int)candidate.x + candidate.width > DASHBOARD_GRID_COLUMNS ||
        (int)candidate.y + candidate.height > DASHBOARD_GRID_ROWS) return false;
    for (uint8_t index = 0; index < page.widgetCount; index++) {
        if (!placed[index] || (int)index == ignoredIndex) continue;
        if (paddedOverlap(candidate, page.widgets[index])) return false;
    }
    return true;
}

bool placeNearestToOriginal(
    DashboardPage &page,
    const bool placed[DASHBOARD_MAX_WIDGETS_PER_PAGE],
    uint8_t widgetIndex
) {
    DashboardWidget candidate = page.widgets[widgetIndex];
    const uint8_t originalX = candidate.x;
    const uint8_t originalY = candidate.y;
    bool found = false;
    uint32_t bestScore = 0xFFFFFFFFU;
    DashboardWidget best = candidate;
    for (uint16_t y = 0;
         y + candidate.height <= DASHBOARD_GRID_ROWS;
         y++) {
        for (uint16_t x = 0;
             x + candidate.width <= DASHBOARD_GRID_COLUMNS;
             x++) {
            candidate.x = (uint8_t)x;
            candidate.y = (uint8_t)y;
            if (!fitsPlaced(page, placed, candidate, widgetIndex)) continue;
            const int dx = (int)x - originalX;
            const int dy = (int)y - originalY;
            const uint32_t score = (uint32_t)(dx * dx + dy * dy);
            if (!found || score < bestScore) {
                found = true;
                bestScore = score;
                best = candidate;
            }
        }
    }
    if (found) page.widgets[widgetIndex] = best;
    return found;
}

bool reflowForCandidate(
    const DashboardPage &source,
    uint8_t candidateIndex,
    const DashboardWidget &candidate,
    DashboardPage &result
) {
    result = source;
    result.widgets[candidateIndex] = candidate;
    bool placed[DASHBOARD_MAX_WIDGETS_PER_PAGE] = {false};
    placed[candidateIndex] = true;
    for (uint8_t index = 0; index < result.widgetCount; index++) {
        if (index == candidateIndex) continue;
        if (!fitsPlaced(result, placed, result.widgets[index], index) &&
            !placeNearestToOriginal(result, placed, index)) return false;
        placed[index] = true;
    }
    return true;
}

bool applyWidgetCandidate(const DashboardWidget &candidate) {
    const DashboardLayoutSchema1 before = workingLayout;
    DashboardPage &page = workingLayout.pages[selectedDashboard];
    DashboardWidget bounded = candidate;
    if (bounded.width > DASHBOARD_GRID_COLUMNS ||
        bounded.height > DASHBOARD_GRID_ROWS) return false;
    const uint8_t maximumX = DASHBOARD_GRID_COLUMNS - bounded.width;
    const uint8_t maximumY = DASHBOARD_GRID_ROWS - bounded.height;
    if (bounded.x > maximumX) bounded.x = maximumX;
    if (bounded.y > maximumY) bounded.y = maximumY;
    if (fitsPage(page, bounded, selectedWidget)) {
        page.widgets[selectedWidget] = bounded;
    } else {
        DashboardPage reflowed;
        if (!reflowForCandidate(
                page, selectedWidget, bounded, reflowed)) {
            UiManager_showRuntimeToast(
                "NO ROOM", "REMOVE OR SHRINK A NEARBY COLUMN FIRST");
            return false;
        }
        page = reflowed;
        UiManager_showRuntimeToast(
            "LAYOUT REFLOWED", "COLUMNS SNAPPED TO OPEN POSITIONS");
    }
    undoLayout = before;
    undoAvailable = true;
    layoutDirty = true;
    redraw();
    return true;
}

void addColumn() {
    DashboardPage &page = workingLayout.pages[selectedDashboard];
    if (page.widgetCount >= DASHBOARD_MAX_WIDGETS_PER_PAGE) {
        UiManager_showRuntimeToast("COLUMN LIMIT", "MAXIMUM 8 COLUMNS");
        return;
    }
    DashboardWidget candidate;
    candidate.id = nextWidgetId(page);
    candidate.width = DASHBOARD_GRID_MIN_WIDGET_WIDTH;
    candidate.height = DASHBOARD_GRID_MIN_WIDGET_HEIGHT;
    candidate.focusOrder = page.widgetCount;
    configureFunction(candidate, FUNCTION_GPS_SPEED);
    if (!placeWidget(page, candidate)) {
        UiManager_showRuntimeToast(
            "NO ROOM", "SHRINK OR REMOVE A COLUMN FIRST");
        return;
    }
    undoLayout = workingLayout;
    undoAvailable = true;
    page.widgets[page.widgetCount] = candidate;
    selectedWidget = page.widgetCount;
    page.widgetCount++;
    layoutDirty = true;
    redraw();
}

void removeColumn() {
    DashboardPage &page = workingLayout.pages[selectedDashboard];
    if (page.widgetCount <= 1 || selectedWidget >= page.widgetCount) return;
    undoLayout = workingLayout;
    undoAvailable = true;
    for (uint8_t index = selectedWidget; index + 1 < page.widgetCount; index++) {
        page.widgets[index] = page.widgets[index + 1];
    }
    page.widgets[page.widgetCount - 1] = DashboardWidget();
    page.widgetCount--;
    if (selectedWidget >= page.widgetCount) selectedWidget = page.widgetCount - 1;
    layoutDirty = true;
    redraw();
}

void setWidgetSize(int option) {
    DashboardPage &page = workingLayout.pages[selectedDashboard];
    if (selectedWidget >= page.widgetCount || option < 0 || option > 2) return;
    DashboardWidget candidate = page.widgets[selectedWidget];
    const DashboardWidgetDefinition *definition =
        DashboardWidget_definition(candidate.type);
    if (definition == nullptr) return;
    const uint8_t minimumWidth = DashboardWidget_minimumWidth(candidate);
    const uint8_t mediumWidth = candidate.type ==
            DASHBOARD_WIDGET_CHANNEL_MONITOR
        ? DashboardWidget_preferredChannelWidth(
            DashboardWidget_channelCount(candidate))
        : (definition->maximumWidth > 69 ? 69 : definition->maximumWidth);
    const uint8_t mediumHeight = definition->maximumHeight > 60
        ? 60 : definition->maximumHeight;
    if (option == 0) {
        candidate.width = minimumWidth;
        candidate.height = definition->minimumHeight;
    } else if (option == 1) {
        candidate.width = mediumWidth < minimumWidth
            ? minimumWidth : mediumWidth;
        candidate.height = mediumHeight;
    } else {
        candidate.width = definition->maximumWidth;
        candidate.height = definition->maximumHeight;
    }
    applyWidgetCandidate(candidate);
}

void applyColumnOption(int action) {
    DashboardPage &page = workingLayout.pages[selectedDashboard];
    if (selectedWidget >= page.widgetCount) return;
    if (action >= OPTION_SIZE_BASE && action < OPTION_SIZE_BASE + 3) {
        setWidgetSize(action - OPTION_SIZE_BASE);
        return;
    }
    DashboardWidget candidate = page.widgets[selectedWidget];
    if (action >= OPTION_STYLE_BASE && action < OPTION_STYLE_BASE + 4) {
        candidate.style = (DashboardWidgetStyle)(action - OPTION_STYLE_BASE);
    } else if (action >= OPTION_ACTION_BASE &&
        action < OPTION_ACTION_BASE + DASHBOARD_ACTION_COUNT) {
        candidate.action =
            (DashboardActionType)(action - OPTION_ACTION_BASE);
    } else if (action >= OPTION_CHANNELS_BASE &&
        action < OPTION_CHANNELS_BASE + 4 &&
        candidate.type == DASHBOARD_WIDGET_CHANNEL_MONITOR) {
        static const uint8_t COUNTS[] = {4, 6, 8, 12};
        candidate.option = COUNTS[action - OPTION_CHANNELS_BASE];
        candidate.width = DashboardWidget_preferredChannelWidth(
            candidate.option);
    } else if (action >= OPTION_SINGLE_CHANNEL_BASE &&
        action < OPTION_SINGLE_CHANNEL_BASE + CRSF_CHANNEL_COUNT &&
        (candidate.source == DASHBOARD_SOURCE_OUTPUT_CHANNEL ||
         candidate.source == DASHBOARD_SOURCE_DIGITAL_TRIM)) {
        candidate.option = action - OPTION_SINGLE_CHANNEL_BASE;
    } else {
        return;
    }
    applyWidgetCandidate(candidate);
}

void applyFunction(int row) {
    if (row < 0 || row >= FUNCTION_COUNT) return;
    DashboardPage &page = workingLayout.pages[selectedDashboard];
    DashboardWidget candidate = page.widgets[selectedWidget];
    configureFunction(candidate, (BuilderFunction)row);
    const DashboardWidgetDefinition *definition =
        DashboardWidget_definition(candidate.type);
    if (definition == nullptr) return;
    const uint8_t minimumWidth = DashboardWidget_minimumWidth(candidate);
    if (candidate.width < minimumWidth) {
        candidate.width = minimumWidth;
    }
    if (candidate.height < definition->minimumHeight) {
        candidate.height = definition->minimumHeight;
    }
    if (candidate.width > definition->maximumWidth) {
        candidate.width = definition->maximumWidth;
    }
    if (candidate.height > definition->maximumHeight) {
        candidate.height = definition->maximumHeight;
    }
    if (applyWidgetCandidate(candidate)) {
        navigate(SCREEN_MODEL_DASHBOARD_EDITOR);
    }
}

void createCustom() {
    DashboardLayoutSchema1 candidate = workingLayout;
    uint8_t createdIndex = 0;
    if (!DashboardLayout_addCustom(candidate, &createdIndex)) {
        UiManager_showRuntimeToast(
            "DASHBOARD LIMIT", "ONLY 3 CUSTOM DASHBOARDS ARE AVAILABLE");
        return;
    }
    if (!DashboardLayoutStore_save(candidate)) {
        UiManager_showRuntimeToast(
            "DASHBOARD NOT CREATED", "STORAGE WRITE FAILED");
        return;
    }
    workingLayout = candidate;
    storedLayout = candidate;
    selectedDashboard = createdIndex;
    selectedWidget = 0;
    selectedRow = 0;
    layoutDirty = false;
    undoAvailable = false;
    selectForModel(selectedDashboard, false);
    exitPromptVisible = false;
    navigate(SCREEN_MODEL_DASHBOARD_EDITOR);
}

void activateDashboardTab(int tab) {
    if (tab < 0) return;
    rebuildDashboardRows();
    if (tab < dashboardRowCount) {
        const uint8_t nextDashboard = dashboardRows[tab];
        const bool saved = workingModel.dashboard.activeDashboard ==
                nextDashboard
            ? saveShortcuts(false)
            : selectForModel(nextDashboard, false);
        if (!saved) return;
        selectedDashboard = nextDashboard;
        selectedRow = 0;
        redraw();
    } else if (tab == dashboardRowCount &&
        DashboardLayout_customCount(workingLayout) <
            DASHBOARD_MAX_CUSTOM_PAGES) {
        createCustom();
    }
}

void resetShortcuts() {
    const DashboardConfig defaults;
    bool changed = false;
    for (uint8_t index = 0; index < 4; index++) {
        if (workingModel.dashboard.shortcuts[index] ==
            defaults.shortcuts[index]) continue;
        workingModel.dashboard.shortcuts[index] = defaults.shortcuts[index];
        changed = true;
    }
    if (!changed) {
        UiManager_showRuntimeToast(
            "SHORTCUTS UNCHANGED", "DEFAULT SHORTCUTS ARE ALREADY ACTIVE");
        return;
    }
    shortcutsDirty = true;
    if (!saveShortcuts(false)) return;
    UiManager_showRuntimeToast(
        "SHORTCUTS RESET", "DEFAULT BOTTOM BAR RESTORED");
    redraw();
}

void activateActionRow(int row) {
    if (row == 0 &&
        selectedDashboard != DASHBOARD_CLASSIC_PAGE_INDEX) {
        workingLayout = storedLayout;
        selectedWidget = 0;
        selectedRow = 0;
        layoutDirty = false;
        undoAvailable = false;
        exitPromptVisible = false;
        navigate(SCREEN_MODEL_DASHBOARD_EDITOR);
    } else if (row == 1 &&
        selectedDashboard != DASHBOARD_CLASSIC_PAGE_INDEX) {
        selectedRow = 0;
        navigate(SCREEN_MODEL_DASHBOARD_PRESET);
    } else if (row == 2 &&
        selectedDashboard != DASHBOARD_CLASSIC_PAGE_INDEX) {
        navigate(SCREEN_MODEL_DASHBOARD_RESET_CONFIRM);
    } else if (row == 3 &&
        selectedDashboard != DASHBOARD_CLASSIC_PAGE_INDEX) {
        if (saveShortcuts()) {
            navigate(SCREEN_MODEL_DASHBOARD_DELETE_CONFIRM);
        }
    } else {
        const int shortcutStart = shortcutRowStart();
        if (row >= shortcutStart && row < shortcutStart + 4) {
            UiTabbedMenuView_openDropdownForItem(row);
        } else if (row == shortcutStart + 4) {
            resetShortcuts();
        }
    }
}

void applyPreset(int row) {
    if (selectedDashboard == DASHBOARD_CLASSIC_PAGE_INDEX || row < 0 ||
        row >= DASHBOARD_PRESET_CUSTOM) return;
    const DashboardLayoutSchema1 before = workingLayout;
    if (!DashboardLayout_applyPreset(
            workingLayout.pages[selectedDashboard],
            (DashboardPreset)row)) return;
    if (memcmp(&before, &workingLayout, sizeof(before)) != 0) {
        undoLayout = before;
        undoAvailable = true;
        layoutDirty = true;
    }
    selectedWidget = 0;
    selectedRow = 0;
    UiManager_showRuntimeToast(
        "PRESET READY", "REVIEW THE DASHBOARD, THEN SAVE OR DISCARD");
    exitPromptVisible = false;
    navigate(SCREEN_MODEL_DASHBOARD_EDITOR);
}

bool saveDashboardSelection(uint8_t index, uint8_t pageIndex) {
    ModelConfig model;
    if (!ModelManager_loadModelFromStorage(index, model)) return false;
    if (model.dashboard.activeDashboard == pageIndex) return true;
    model.dashboard.activeDashboard = pageIndex;
    const bool saved = index == modelIndex
        ? ModelManager_commitActiveModel(
            index, model, ACTIVE_MODEL_COMMIT_LIVE_TUNING)
        : ModelManager_saveModelToStorage(index, model);
    if (!saved) return false;
    if (index == modelIndex) {
        workingModel = model;
        UiManager_setDashboardConfiguration(workingModel.dashboard);
    }
    return true;
}

bool rollbackDashboardSelections(uint32_t changedModels, uint8_t pageIndex) {
    bool restored = true;
    for (uint8_t index = 1; index <= MODEL_COUNT_MAX; index++) {
        if ((changedModels & (1UL << (index - 1))) == 0) continue;
        restored = saveDashboardSelection(index, pageIndex) && restored;
    }
    return restored;
}

bool remapDeletedDashboardSelections(
    uint8_t pageIndex,
    uint32_t &changedModels,
    bool &rollbackComplete
) {
    changedModels = 0;
    rollbackComplete = true;
    const uint8_t count = ModelManager_getModelCount();

    // Validate every affected record before changing the first one.
    for (uint8_t index = 1; index <= count; index++) {
        ModelConfig model;
        if (!ModelManager_loadModelFromStorage(index, model)) return false;
        if (model.dashboard.activeDashboard != pageIndex) continue;
        changedModels |= 1UL << (index - 1);
    }

    uint32_t appliedModels = 0;
    for (uint8_t index = 1; index <= count; index++) {
        const uint32_t bit = 1UL << (index - 1);
        if ((changedModels & bit) == 0) continue;
        if (!saveDashboardSelection(index, DASHBOARD_CLASSIC_PAGE_INDEX)) {
            rollbackComplete = rollbackDashboardSelections(
                appliedModels, pageIndex);
            return false;
        }
        appliedModels |= bit;
    }
    return true;
}

void confirmDeleteDashboard() {
    if (selectedDashboard == DASHBOARD_CLASSIC_PAGE_INDEX ||
        !DashboardLayout_isPageEnabled(storedLayout, selectedDashboard)) {
        return;
    }
    const uint8_t deletedDashboard = selectedDashboard;
    uint32_t changedModels = 0;
    bool rollbackComplete = true;
    if (!remapDeletedDashboardSelections(
            deletedDashboard, changedModels, rollbackComplete)) {
        UiManager_hideConfirmation();
        UiManager_showRuntimeToast(
            "DELETE STOPPED",
            rollbackComplete ? "LAYOUT AND MODEL SELECTIONS WERE RESTORED" :
                "LAYOUT KEPT; SOME MODEL SELECTIONS NEED REVIEW"
        );
        selectedRow = 0;
        navigate(SCREEN_MODEL_DASHBOARD_SETTINGS);
        return;
    }
    DashboardLayoutSchema1 candidate = storedLayout;
    if (!DashboardLayout_removeCustom(candidate, deletedDashboard) ||
        !DashboardLayoutStore_save(candidate)) {
        const bool restored = rollbackDashboardSelections(
            changedModels, deletedDashboard);
        UiManager_hideConfirmation();
        UiManager_showRuntimeToast(
            "DASHBOARD NOT DELETED",
            restored ? "LAYOUT AND MODEL SELECTIONS WERE RESTORED" :
                "LAYOUT KEPT; SOME MODEL SELECTIONS NEED REVIEW"
        );
        selectedRow = 0;
        navigate(SCREEN_MODEL_DASHBOARD_SETTINGS);
        return;
    }
    storedLayout = candidate;
    workingLayout = candidate;
    layoutDirty = false;
    undoAvailable = false;
    selectedDashboard = DASHBOARD_CLASSIC_PAGE_INDEX;
    selectedRow = 0;
    UiManager_hideConfirmation();
    UiManager_showRuntimeToast("DASHBOARD DELETED", "CUSTOM SLOT IS AVAILABLE");
    navigate(SCREEN_MODEL_DASHBOARD_SETTINGS);
}

void confirmResetToClassic() {
    if (selectedDashboard == DASHBOARD_CLASSIC_PAGE_INDEX ||
        !DashboardLayout_isPageEnabled(storedLayout, selectedDashboard)) {
        return;
    }
    DashboardLayoutSchema1 classic;
    DashboardLayout_makeClassic(classic);
    DashboardLayoutSchema1 candidate = storedLayout;
    char title[DASHBOARD_PAGE_TITLE_CAPACITY];
    memcpy(title, candidate.pages[selectedDashboard].title, sizeof(title));
    candidate.pages[selectedDashboard] = classic.pages[0];
    memcpy(candidate.pages[selectedDashboard].title, title, sizeof(title));
    candidate.pages[selectedDashboard].title[sizeof(title) - 1] = '\0';
    if (!DashboardLayoutStore_save(candidate)) {
        UiManager_showRuntimeToast(
            "DASHBOARD NOT RESET", "STORAGE WRITE FAILED");
        return;
    }
    storedLayout = candidate;
    workingLayout = candidate;
    layoutDirty = false;
    undoAvailable = false;
    UiManager_hideConfirmation();
    UiManager_showRuntimeToast("DASHBOARD RESET", "CLASSIC LAYOUT RESTORED");
    selectedRow = 0;
    navigate(SCREEN_MODEL_DASHBOARD_SETTINGS);
}

bool saveShortcuts(bool showToast) {
    if (!shortcutsDirty) return true;
    if (!ModelManager_commitActiveModel(
            modelIndex, workingModel, ACTIVE_MODEL_COMMIT_LIVE_TUNING)) {
        UiManager_showRuntimeToast(
            "SHORTCUTS NOT SAVED", "MODEL STORAGE WRITE FAILED");
        return false;
    }
    shortcutsDirty = false;
    UiManager_setDashboardConfiguration(workingModel.dashboard);
    if (showToast) {
        UiManager_showRuntimeToast(
            "SHORTCUTS SAVED", "CURRENT MODEL UPDATED");
    }
    return true;
}

void requestEditorExit() {
    if (!layoutDirty) {
        exitPromptVisible = false;
        selectedRow = 0;
        navigate(SCREEN_MODEL_DASHBOARD_SETTINGS);
        return;
    }
    selectedRow = EXIT_SAVE;
    exitPromptVisible = true;
    showExitOverlay();
}

void activateExitRow(int row) {
    exitPromptVisible = false;
    UiManager_hideConfirmation();
    if (row == EXIT_SAVE) {
        if (saveLayout()) {
            selectedRow = 0;
            navigate(SCREEN_MODEL_DASHBOARD_SETTINGS);
        } else {
            redraw();
        }
    } else if (row == EXIT_DISCARD) {
        workingLayout = storedLayout;
        layoutDirty = false;
        undoAvailable = false;
        selectedRow = 0;
        navigate(SCREEN_MODEL_DASHBOARD_SETTINGS);
    } else if (row == EXIT_UNDO) {
        if (undoAvailable) {
            workingLayout = undoLayout;
            undoAvailable = false;
            layoutDirty = memcmp(
                &workingLayout, &storedLayout, sizeof(workingLayout)) != 0;
            const uint8_t count =
                workingLayout.pages[selectedDashboard].widgetCount;
            if (count > 0 && selectedWidget >= count) {
                selectedWidget = count - 1;
            }
            redraw();
            UiManager_showRuntimeToast("CHANGE UNDONE", "LAYOUT RESTORED");
        } else {
            UiManager_showRuntimeToast("NOTHING TO UNDO", "NO EARLIER CHANGE");
        }
    } else if (row == EXIT_CONTINUE) {
        selectedRow = 0;
    }
}

int rowCount(UiScreen screen) {
    if (screen == SCREEN_MODEL_DASHBOARD_SETTINGS) {
        return homeRowCount();
    }
    if (screen == SCREEN_MODEL_DASHBOARD_PRESET) {
        return DASHBOARD_PRESET_CUSTOM;
    }
    if (screen == SCREEN_MODEL_DASHBOARD_OPTIONS) {
        const DashboardWidget &widget =
            workingLayout.pages[selectedDashboard].widgets[selectedWidget];
        return widget.type == DASHBOARD_WIDGET_CHANNEL_MONITOR ? 4 : 3;
    }
    if (screen == SCREEN_MODEL_DASHBOARD_FUNCTION) {
        return FUNCTION_CATEGORY_COUNT;
    }
    if (screen == SCREEN_MODEL_DASHBOARD_FUNCTION_VALUE) {
        rebuildFunctionRows();
        return functionRowCount;
    }
    return 0;
}

void moveRow(UiScreen screen, int direction) {
    const int count = rowCount(screen);
    if (count <= 0) return;
    selectedRow = (selectedRow + direction + count) % count;
    redraw();
}

void activateRow(UiScreen screen, int row) {
    if (screen == SCREEN_MODEL_DASHBOARD_SETTINGS) {
        activateActionRow(row);
    } else if (screen == SCREEN_MODEL_DASHBOARD_FUNCTION) {
        if (row >= 0 && row < FUNCTION_CATEGORY_COUNT) {
            selectedFunctionCategory = (uint8_t)row;
            selectedRow = 0;
            navigate(SCREEN_MODEL_DASHBOARD_FUNCTION_VALUE);
        }
    } else if (screen == SCREEN_MODEL_DASHBOARD_FUNCTION_VALUE) {
        rebuildFunctionRows();
        if (row >= 0 && row < functionRowCount) {
            applyFunction(functionRows[row]);
        }
    } else if (screen == SCREEN_MODEL_DASHBOARD_PRESET) {
        applyPreset(row);
    } else if (screen == SCREEN_MODEL_DASHBOARD_OPTIONS) {
        UiMenuView_openDropdownForItem(row);
    }
}

}  // namespace

void DashboardSettingsEditor_begin(
    uint8_t activeModelIndex,
    DashboardSettingsEditor_NavigateFn navigateCallback,
    DashboardSettingsEditor_RedrawFn redrawCallback
) {
    modelIndex = activeModelIndex;
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

void DashboardSettingsEditor_setActiveModelIndex(uint8_t activeModelIndex) {
    modelIndex = activeModelIndex;
}

void DashboardSettingsEditor_open() {
    loadWorkingModel();
    loadLayouts();
    shortcutsDirty = false;
    exitPromptVisible = false;
    selectedRow = 0;
    navigate(SCREEN_MODEL_DASHBOARD_SETTINGS);
}

bool DashboardSettingsEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_MODEL_DASHBOARD_SETTINGS ||
        screen == SCREEN_MODEL_DASHBOARD_EDITOR ||
        screen == SCREEN_MODEL_DASHBOARD_FUNCTION ||
        screen == SCREEN_MODEL_DASHBOARD_FUNCTION_VALUE ||
        screen == SCREEN_MODEL_DASHBOARD_OPTIONS ||
        screen == SCREEN_MODEL_DASHBOARD_PRESET ||
        screen == SCREEN_MODEL_DASHBOARD_RESET_CONFIRM ||
        screen == SCREEN_MODEL_DASHBOARD_DELETE_CONFIRM;
}

void DashboardSettingsEditor_render(UiScreen screen) {
    if (screen == SCREEN_MODEL_DASHBOARD_SETTINGS) showHomeScreenSettings();
    else if (screen == SCREEN_MODEL_DASHBOARD_EDITOR) showEditor();
    else if (screen == SCREEN_MODEL_DASHBOARD_FUNCTION) {
        showFunctionCategories();
    }
    else if (screen == SCREEN_MODEL_DASHBOARD_FUNCTION_VALUE) {
        showFunctionPicker();
    }
    else if (screen == SCREEN_MODEL_DASHBOARD_OPTIONS) showColumnOptions();
    else if (screen == SCREEN_MODEL_DASHBOARD_PRESET) showPresetPicker();
    else if (screen == SCREEN_MODEL_DASHBOARD_RESET_CONFIRM) {
        showResetConfirmation();
    }
    else if (screen == SCREEN_MODEL_DASHBOARD_DELETE_CONFIRM) {
        showDeleteConfirmation();
    }
}

void DashboardSettingsEditor_handleBack(UiScreen screen) {
    if (screen == SCREEN_MODEL_DASHBOARD_SETTINGS) {
        const bool saved = workingModel.dashboard.activeDashboard ==
                selectedDashboard
            ? saveShortcuts(false)
            : selectForModel(selectedDashboard, false);
        if (saved) navigate(SCREEN_SETTINGS_RADIO);
    } else if (screen == SCREEN_MODEL_DASHBOARD_EDITOR) {
        requestEditorExit();
    } else if (screen == SCREEN_MODEL_DASHBOARD_FUNCTION) {
        navigate(SCREEN_MODEL_DASHBOARD_EDITOR);
    } else if (screen == SCREEN_MODEL_DASHBOARD_FUNCTION_VALUE) {
        selectedRow = selectedFunctionCategory;
        navigate(SCREEN_MODEL_DASHBOARD_FUNCTION);
    } else if (screen == SCREEN_MODEL_DASHBOARD_OPTIONS) {
        navigate(SCREEN_MODEL_DASHBOARD_EDITOR);
    } else if (screen == SCREEN_MODEL_DASHBOARD_PRESET) {
        selectedRow = 0;
        navigate(SCREEN_MODEL_DASHBOARD_SETTINGS);
    } else if (screen == SCREEN_MODEL_DASHBOARD_RESET_CONFIRM) {
        UiManager_hideConfirmation();
        selectedRow = 0;
        navigate(SCREEN_MODEL_DASHBOARD_SETTINGS);
    } else if (screen == SCREEN_MODEL_DASHBOARD_DELETE_CONFIRM) {
        UiManager_hideConfirmation();
        selectedRow = 0;
        navigate(SCREEN_MODEL_DASHBOARD_SETTINGS);
    }
}

void DashboardSettingsEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (!DashboardSettingsEditor_ownsScreen(screen)) return;
    if (screen == SCREEN_MODEL_DASHBOARD_EDITOR && exitPromptVisible) {
        if (left) {
            activateExitRow(EXIT_CONTINUE);
        } else if (up || down) {
            selectedRow = (selectedRow + (up ? 3 : 1)) % 4;
            showExitOverlay();
        } else if (mid) {
            activateExitRow(selectedRow);
        }
        return;
    }
    if (screen == SCREEN_MODEL_DASHBOARD_RESET_CONFIRM ||
        screen == SCREEN_MODEL_DASHBOARD_DELETE_CONFIRM) {
        if (left) DashboardSettingsEditor_handleBack(screen);
        else if (mid) {
            if (screen == SCREEN_MODEL_DASHBOARD_RESET_CONFIRM) {
                confirmResetToClassic();
            } else {
                confirmDeleteDashboard();
            }
        }
        return;
    }
    if (screen == SCREEN_MODEL_DASHBOARD_EDITOR) {
        if (UiManager_handleDashboardBuilderNavigation(
                left, right, up, down, mid)) {
            const int8_t focused = DashboardWidgetRuntime_focusedWidget();
            if (focused >= 0) selectedWidget = (uint8_t)focused;
            return;
        }
        if (left) requestEditorExit();
        return;
    }
    if (screen == SCREEN_MODEL_DASHBOARD_SETTINGS) {
        if (left) {
            DashboardSettingsEditor_handleBack(screen);
        } else if (right) {
            rebuildDashboardRows();
            if (dashboardRowCount > 1) {
                const int currentTab = rowForDashboard(selectedDashboard);
                activateDashboardTab(
                    (currentTab + 1) % dashboardRowCount);
            }
        } else if (up) {
            moveRow(screen, -1);
        } else if (down) {
            moveRow(screen, 1);
        } else if (mid) {
            activateRow(screen, selectedRow);
        }
        return;
    }
    if (screen == SCREEN_MODEL_DASHBOARD_OPTIONS) {
        if (left) {
            DashboardSettingsEditor_handleBack(screen);
        } else if (up) {
            moveRow(screen, -1);
        } else if (down) {
            moveRow(screen, 1);
        } else if (right || mid) {
            UiMenuView_openDropdownForItem(selectedRow);
        }
        return;
    }
    if (left) {
        DashboardSettingsEditor_handleBack(screen);
    } else if (up) {
        moveRow(screen, -1);
    } else if (down) {
        moveRow(screen, 1);
    } else if (right || mid) {
        activateRow(screen, selectedRow);
    }
}

void DashboardSettingsEditor_handleTouch(UiScreen screen, int action) {
    if (!DashboardSettingsEditor_ownsScreen(screen)) return;
    if (screen == SCREEN_MODEL_DASHBOARD_EDITOR && exitPromptVisible) {
        if (action >= EXIT_ACTION_BASE && action < EXIT_ACTION_BASE + 4) {
            activateExitRow(action - EXIT_ACTION_BASE);
        } else if (action == UI_GLOBAL_ACTION_BACK) {
            activateExitRow(EXIT_CONTINUE);
        }
        return;
    }
    if (action == UI_GLOBAL_ACTION_BACK || action == UI_GLOBAL_ACTION_SAVE) {
        DashboardSettingsEditor_handleBack(screen);
        return;
    }
    if (screen == SCREEN_MODEL_DASHBOARD_SETTINGS &&
        action >= UI_TABBED_MENU_ACTION_TAB_BASE &&
        action < UI_TABBED_MENU_ACTION_TAB_BASE +
            DASHBOARD_MAX_PAGES + 1) {
        activateDashboardTab(action - UI_TABBED_MENU_ACTION_TAB_BASE);
        return;
    }
    if (screen == SCREEN_MODEL_DASHBOARD_RESET_CONFIRM ||
        screen == SCREEN_MODEL_DASHBOARD_DELETE_CONFIRM) {
        if (action == UI_GLOBAL_ACTION_DIALOG_CONFIRM) {
            if (screen == SCREEN_MODEL_DASHBOARD_RESET_CONFIRM) {
                confirmResetToClassic();
            } else {
                confirmDeleteDashboard();
            }
        } else if (action == UI_GLOBAL_ACTION_DIALOG_CANCEL) {
            DashboardSettingsEditor_handleBack(screen);
        }
        return;
    }
    if (screen == SCREEN_MODEL_DASHBOARD_EDITOR) {
        if (action >= UI_DASHBOARD_BUILDER_WIDGET_BASE &&
            action < UI_DASHBOARD_BUILDER_WIDGET_BASE +
                DASHBOARD_MAX_WIDGETS_PER_PAGE) {
            selectedWidget = (uint8_t)(
                action - UI_DASHBOARD_BUILDER_WIDGET_BASE);
            redraw();
        } else if (action == UI_GLOBAL_ACTION_DASHBOARD_BUILDER_ADD) {
            addColumn();
        } else if (action == UI_GLOBAL_ACTION_DASHBOARD_BUILDER_REMOVE) {
            removeColumn();
        } else if (action == UI_GLOBAL_ACTION_DASHBOARD_BUILDER_FUNCTION) {
            selectedRow = 0;
            navigate(SCREEN_MODEL_DASHBOARD_FUNCTION);
        } else if (action == UI_GLOBAL_ACTION_DASHBOARD_BUILDER_SIZE) {
            selectedRow = 0;
            navigate(SCREEN_MODEL_DASHBOARD_OPTIONS);
        }
        return;
    }
    if (screen == SCREEN_MODEL_DASHBOARD_OPTIONS &&
        ((action >= OPTION_SIZE_BASE && action < OPTION_SIZE_BASE + 3) ||
         (action >= OPTION_STYLE_BASE && action < OPTION_STYLE_BASE + 4) ||
         (action >= OPTION_ACTION_BASE &&
            action < OPTION_ACTION_BASE + DASHBOARD_ACTION_COUNT) ||
         (action >= OPTION_CHANNELS_BASE &&
            action < OPTION_CHANNELS_BASE + 4) ||
         (action >= OPTION_SINGLE_CHANNEL_BASE &&
            action < OPTION_SINGLE_CHANNEL_BASE + CRSF_CHANNEL_COUNT))) {
        applyColumnOption(action);
        return;
    }
    if (screen == SCREEN_MODEL_DASHBOARD_SETTINGS &&
        action >= SHORTCUT_ACTION_BASE &&
        action < SHORTCUT_ACTION_BASE + 4 * DASHBOARD_SHORTCUT_COUNT) {
        const int relative = action - SHORTCUT_ACTION_BASE;
        const uint8_t slot = relative / DASHBOARD_SHORTCUT_COUNT;
        shortcutsDirty = DashboardConfig_setShortcut(
            workingModel.dashboard,
            slot,
            (DashboardShortcutType)(relative % DASHBOARD_SHORTCUT_COUNT)
        ) || shortcutsDirty;
        redraw();
        return;
    }
    if (action >= 0 && action < rowCount(screen)) {
        selectedRow = action;
        activateRow(screen, action);
    }
}

void DashboardSettingsEditor_handleFocus(UiScreen screen, int itemOrAction) {
    if (!DashboardSettingsEditor_ownsScreen(screen)) return;
    if (itemOrAction >= 0 && itemOrAction < rowCount(screen)) {
        selectedRow = itemOrAction;
    }
}
