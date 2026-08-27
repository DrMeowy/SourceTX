#ifndef UI_MANAGER_H
#define UI_MANAGER_H

#include <Arduino.h>
#include <lvgl.h>

#include "Types.h"
#include "ModelTimer.h"
#include "OutputTestSafety.h"
#include "UiValueEditorView.h"
#include "UiInlineDropdown.h"
#include "UiInlineSlider.h"
#include "UiCrsfParameterDialogView.h"
#include "UiConfirmDialogView.h"
#include "StartupPreflight.h"
#include "ReceiverMatchView.h"
#include "DisplayOrientation.h"

struct SourceTxUpdateSnapshot;
struct TelemetrySessionSnapshot;
struct GpsLapTimerSnapshot;

typedef void (*UiManager_ItemActivateFn)(int itemIndex);
typedef void (*UiManager_ItemFocusFn)(int itemIndex);

// Staged startup displays the splash before constructing the main UI.
void UiManager_beginBootstrap();
void UiManager_finishBegin();
void UiManager_begin();
void UiManager_update();
bool UiManager_restartDisplay(DisplayOrientation orientation);

void UiManager_updateBottomDock(BottomNavItem highlightedItem);
// Non-dashboard pages use a persistent top-left Back control. The bottom bar
// is reserved for contextual actions such as Save, Done, or model management.
void UiManager_setContextActions(bool showSave);
// Auto-committing pages use Done as a navigation action instead of implying
// that settings remain unsaved.
void UiManager_setContextDone();
void UiManager_showConfirmation(
    const char *title,
    const char *message,
    const char *confirmText,
    bool showCancel,
    bool danger
);
void UiManager_showChoiceConfirmation(
    const char *title,
    const char *message,
    const char *confirmText,
    const char *cancelText,
    bool confirmSuccess,
    bool confirmDanger,
    bool cancelDanger
);
void UiManager_showActionDialog(
    const char *title,
    const char *message,
    const UiConfirmDialogAction actions[],
    uint8_t actionCount,
    uint8_t selectedAction
);
void UiManager_showStatusDialog(
    const char *title,
    const char *message,
    int progressPercent = -1
);
void UiManager_hideConfirmation();
bool UiManager_isConfirmationVisible();
void UiManager_showReceiverMatch(
    const char *title,
    const char *message,
    const ReceiverMatchViewButton buttons[],
    uint8_t buttonCount
);
void UiManager_hideReceiverMatch();
bool UiManager_isReceiverMatchVisible();
void UiManager_raiseReceiverMatch();
void UiManager_applyTheme(UiThemeMode mode, UiAccentColor accent);
void UiManager_setDashboardFocus(DashboardFocus focus);
void UiManager_setModelLabel(
    uint8_t modelIndex,
    const char *modelName,
    const char *vehicleDescription,
    ModelImageId imageId
);

void UiManager_setDashboardTimer(
    uint8_t timerIndex,
    const ModelTimerSnapshot &timer
);

void UiManager_showBootSplash();
void UiManager_showDashboard();
void UiManager_showCustomDashboard(
    const DashboardLayoutSchema1 &layout,
    uint8_t dashboardIndex,
    const char *modelName,
    const char *modelDescription,
    ModelImageId modelImage,
    uint8_t activeModelIndex
);
void UiManager_showDashboardBuilderPreview(
    const DashboardLayoutSchema1 &layout,
    uint8_t dashboardIndex,
    const char *modelName,
    const char *modelDescription,
    ModelImageId modelImage,
    uint8_t activeModelIndex,
    uint8_t selectedWidget,
    bool addAvailable,
    bool removeAvailable,
    bool functionAvailable,
    bool sizeAvailable
);
bool UiManager_handleDashboardBuilderNavigation(
    bool left,
    bool right,
    bool up,
    bool down,
    bool select
);
void UiManager_showSettingsDrawer(
    const char *const categories[],
    int categoryCount,
    int selectedCategory
);
void UiManager_showSettingsWorkspace(
    const char *categoryTitle,
    const char *const categories[],
    int categoryCount,
    int selectedCategory,
    const char *const items[],
    int itemCount,
    int selectedItem,
    bool categoryFocused
);
void UiManager_showPage(const char *title, const char *text);
void UiManager_showTwoColumnPage(
    const char *title,
    const char *leftTitle,
    const char *leftText,
    const char *rightTitle,
    const char *rightText
);
void UiManager_setDashboardConfiguration(
    const DashboardConfig &configuration
);
void UiManager_showRuntimeToast(const char *title, const char *detail);
void UiManager_showTelemetryOverview(const TelemetryState &telemetry);
void UiManager_showTelemetrySession(const TelemetrySessionSnapshot &session);
void UiManager_showTelemetrySpeedRun(
    const TelemetryState &telemetry,
    const TelemetrySessionSnapshot &session
);
void UiManager_showTelemetryLapTimer(
    const GpsLapTimerSnapshot &snapshot
);
void UiManager_showAbout(int selectedAction);
void UiManager_showModelGarage(
    const char *const labels[],
    int modelCount,
    int selectedIndex,
    int activeIndex,
    const char *description,
    ModelImageId imageId,
    const char *status,
    bool createAvailable,
    bool copyAvailable,
    bool pasteAvailable,
    bool deleteAvailable
);
void UiManager_showModelTemplates(
    uint8_t modelIndex,
    const char *modelName,
    const char *description,
    ModelImageId imageId,
    bool active,
    const char *const templateNames[],
    int templateCount,
    int selectedTemplate
);
void UiManager_showModelRename(
    uint8_t modelIndex,
    const char *fieldName,
    const char *name,
    uint8_t cursor,
    uint8_t maximumLength,
    bool selectAll
);
void UiManager_showTextKeyboard(
    const char *title,
    const char *context,
    const char *fieldName,
    const char *text,
    uint8_t cursor,
    uint8_t maximumLength,
    bool passwordMode,
    bool revealPassword = false
);
void UiManager_showFirmwareUpdate(
    const SourceTxUpdateSnapshot &snapshot,
    int selectedAction
);
void UiManager_showThrottleCurve(
    const ThrottleCurveConfig &curve,
    bool reverseCurve,
    int selectedIndex
);
void UiManager_showDrExpoEditor(
    const ModelConfig &model,
    int channelIndex,
    bool editingRate,
    bool positiveSide
);
void UiManager_showChannelEditor(
    const char *title,
    int channelIndex,
    bool channelFocused,
    const UiValueEditorField fields[],
    int fieldCount,
    int selectedField,
    const UiValueEditorActions &actions
);
void UiManager_showMenuList(
    const char *title,
    const char *subtitle,
    const char *const items[],
    int itemCount,
    int selectedIndex,
    const char *footer
);
void UiManager_showTabbedChannelEditor(
    const char *title,
    int channelIndex,
    bool channelFocused,
    const char *const tabs[],
    int tabCount,
    int selectedTab,
    const UiValueEditorField fields[],
    int fieldCount,
    int selectedField,
    const UiValueEditorActions &actions
);
void UiManager_showMenuListWithDropdowns(
    const char *title,
    const char *subtitle,
    const char *const items[],
    int itemCount,
    int selectedIndex,
    const char *footer,
    const UiInlineDropdownSpec dropdowns[],
    int dropdownCount
);
void UiManager_showMenuListWithControls(
    const char *title,
    const char *subtitle,
    const char *const items[],
    int itemCount,
    int selectedIndex,
    const char *footer,
    const UiInlineDropdownSpec dropdowns[],
    int dropdownCount,
    const UiInlineSliderSpec sliders[],
    int sliderCount
);
void UiManager_showTabbedMenu(
    const char *title,
    const char *const tabs[],
    int tabCount,
    int selectedTab,
    int activeTab,
    const char *const items[],
    int itemCount,
    int selectedItem,
    const char *footer
);
void UiManager_showTabbedMenuWithDropdowns(
    const char *title,
    const char *const tabs[],
    int tabCount,
    int selectedTab,
    int activeTab,
    const char *const items[],
    int itemCount,
    int selectedItem,
    const char *footer,
    const UiInlineDropdownSpec dropdowns[],
    int dropdownCount
);
void UiManager_showTabbedMenuWithControls(
    const char *title,
    const char *const tabs[],
    int tabCount,
    int selectedTab,
    int activeTab,
    const char *const items[],
    int itemCount,
    int selectedItem,
    const char *footer,
    const UiInlineDropdownSpec dropdowns[],
    int dropdownCount,
    const UiInlineSliderSpec sliders[],
    int sliderCount
);
void UiManager_updateMenuItemText(int itemIndex, const char *text);
void UiManager_updateTabbedMenuItemText(int itemIndex, const char *text);
void UiManager_showCardGrid(
    const char *title,
    const char *const items[],
    int itemCount,
    int selectedIndex
);
void UiManager_showThemeSettings(
    UiThemeMode mode,
    UiAccentColor accent,
    int selectedRow
);
void UiManager_showValueEditor(
    const char *title,
    const char *context,
    const UiValueEditorField fields[],
    int fieldCount,
    int selectedField,
    const UiValueEditorActions &actions
);

void UiManager_showValueEditor(
    const char *title,
    const char *unit,
    int value,
    int minValue,
    int maxValue,
    int step,
    const char *label,
    UiScreen returnScreen
);
void UiManager_updateChannelEditorLive(int outputPercent);
void UiManager_showChannelToggles(
    const char *title,
    const char *const labels[],
    const bool values[],
    int selectedChannel
);
void UiManager_showInputMap(
    int channelIndex,
    int selectedField,
    bool channelFocused,
    const char *sourceOptions,
    int selectedSource,
    const char *functionOptions,
    int selectedFunction,
    const char *secondaryOptions,
    int selectedSecondary,
    bool sourceAssigned,
    bool showSecondary,
    bool canCalibrate,
    bool canRunWizard
);
void UiManager_updateValueEditorField(int fieldIndex, const char *value);
void UiManager_updateValueEditorMeter(int fieldIndex, int meterValue);
void UiManager_updateValueEditorContext(const char *context);
void UiManager_showChannelMonitor(uint8_t bank);
void UiManager_showServoView();
void UiManager_showOutputTestSafetyCheck();
void UiManager_showStartupPreflight(
    const StartupPreflightSnapshot &snapshot
);
void UiManager_updateOutputTestSafetyCheck(
    const OutputTestSafetySnapshot &snapshot,
    int throttlePercent,
    bool throttleMapped
);
void UiManager_showCrsfCommand(
    const char *commandName,
    const char *stateText,
    const char *detailText,
    const char *actionText,
    uint8_t holdProgress,
    bool danger
);
bool UiManager_consumeCrsfCommandCancelRequest();
void UiManager_showCrsfFolderDialog(
    const char *title,
    const UiCrsfParameterDialogRow rows[],
    int rowCount,
    int selectedRow
);
void UiManager_showCrsfValueDialog(
    const char *title,
    const char *context,
    const char *value,
    bool editable
);
bool UiManager_isCrsfCommandActionHeld();
void UiManager_setItemActivateCallback(UiManager_ItemActivateFn callback);
void UiManager_setItemFocusCallback(UiManager_ItemFocusFn callback);

#endif
