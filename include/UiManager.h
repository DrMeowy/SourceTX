#ifndef UI_MANAGER_H
#define UI_MANAGER_H

#include <Arduino.h>
#include <lvgl.h>

#include "Types.h"
#include "ModelTimer.h"
#include "OutputTestSafety.h"
#include "UiValueEditorView.h"
#include "StartupPreflight.h"

// ==========================================================
// UI MANAGER
// ==========================================================

typedef void (*UiManager_ItemActivateFn)(int itemIndex);
typedef void (*UiManager_ItemFocusFn)(int itemIndex);

void UiManager_begin();
void UiManager_update();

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
void UiManager_hideConfirmation();
bool UiManager_isConfirmationVisible();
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
void UiManager_showAbout(int selectedAction);
void UiManager_showModelGarage(
    const char *const labels[],
    int modelCount,
    int selectedIndex,
    int activeIndex,
    const char *footer,
    bool createAvailable,
    bool pasteAvailable,
    bool deleteAvailable
);
void UiManager_showModelSetup(
    uint8_t modelIndex,
    const char *modelName,
    const char *description,
    ModelImageId imageId,
    bool active,
    int selectedAction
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
    uint8_t maximumLength
);
void UiManager_showTextKeyboard(
    const char *title,
    const char *context,
    const char *fieldName,
    const char *text,
    uint8_t cursor,
    uint8_t maximumLength,
    bool passwordMode
);
void UiManager_showModelImagePicker(ModelImageId selected);
void UiManager_showThrottleCurve(
    const ThrottleCurveConfig &curve,
    bool reverseCurve,
    int selectedIndex
);
void UiManager_showDrExpoEditor(
    const ModelConfig &model,
    int channelIndex,
    bool editingRate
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
void UiManager_showChannelMonitor(uint8_t bank);
void UiManager_showInputMonitor();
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
bool UiManager_isCrsfCommandActionHeld();
void UiManager_setItemActivateCallback(UiManager_ItemActivateFn callback);
void UiManager_setItemFocusCallback(UiManager_ItemFocusFn callback);

#endif
