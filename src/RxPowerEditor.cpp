#include "RxPowerEditor.h"

#include <Arduino.h>
#include <stdio.h>

#include "BatterySafety.h"
#include "ModelManager.h"
#include "RxBatteryCalibration.h"
#include "SharedState.h"
#include "TransmitterMenuIds.h"
#include "UiManager.h"
#include "UiTabbedMenuView.h"
#include "UiValueEditorView.h"

namespace {

enum BatteryTab : uint8_t { TAB_TX = 0, TAB_RX = 1 };
enum ValueKind : uint8_t { VALUE_NONE = 0, VALUE_RX_CALIBRATION };

constexpr int TX_ROW_COUNT = 5;
constexpr int RX_ROW_COUNT = 8;
constexpr int UI_TX_BATTERY_TYPE_BASE = 7000;
constexpr int UI_TX_BATTERY_WARNINGS_BASE = 7010;
constexpr int UI_TX_BATTERY_LOW_BASE = 7020;
constexpr int UI_TX_BATTERY_CRITICAL_BASE = 7040;
constexpr int UI_RX_BATTERY_CELLS_BASE = 7100;
constexpr int UI_RX_BATTERY_WARNINGS_BASE = 7110;
constexpr int UI_RX_BATTERY_LOW_BASE = 7120;
constexpr int UI_RX_BATTERY_CRITICAL_BASE = 7140;

RxPowerEditor_NavigateFn navigateFn = nullptr;
RxPowerEditor_RedrawFn redrawFn = nullptr;
ModelConfig workingModel;
TransmitterSettings workingTx;
uint8_t activeModelIndex = 1;
BatteryTab selectedTab = TAB_RX;
int selectedRows[2] = {1, 2};
UiScreen returnScreen = SCREEN_DASHBOARD;
ValueKind valueKind = VALUE_NONE;
int selectedField = 0;
bool modelDirty = false;
bool txDirty = false;
uint32_t calibrationReportedMv = 0;
uint32_t calibrationMeasuredMv = 0;
uint32_t lastRefreshMs = 0;
char footer[64] = "";

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

int rowCount() {
    return selectedTab == TAB_TX ? TX_ROW_COUNT : RX_ROW_COUNT;
}

bool readTelemetry(TelemetryState &telemetry) {
    return SharedState_getTelemetry(telemetry, 0) &&
        telemetry.online && telemetry.receiverBatteryValid;
}

bool publishModel() {
    return ModelManager_previewActiveModel(activeModelIndex, workingModel);
}

void loadWorking() {
    uint8_t index = activeModelIndex;
    if (!SharedState_getActiveModel(workingModel, index, 0)) {
        activeModelIndex = 1;
        workingModel = ModelManager_createDefaultModel(activeModelIndex);
    } else activeModelIndex = index;
    RxBatteryCalibration::sanitize(workingModel.rxBattery);
    workingTx = BatterySafety_settings();
    modelDirty = false;
    txDirty = false;
}

void saveAndClose() {
    bool saved = true;
    if (modelDirty) {
        RxBatteryCalibration::sanitize(workingModel.rxBattery);
        if (ModelManager_commitActiveModel(
                activeModelIndex,
                workingModel,
                ACTIVE_MODEL_COMMIT_LIVE_TUNING
            )) {
            modelDirty = false;
        } else saved = false;
    }
    if (txDirty) {
        if (ModelManager_saveTransmitterSettings(workingTx)) {
            BatterySafety_configure(workingTx);
            txDirty = false;
        } else saved = false;
    }
    if (!saved) {
        UiManager_showRuntimeToast("SAVE FAILED", "BATTERY SETTINGS REMAIN UNSAVED");
        return;
    }
    navigate(returnScreen);
}

void markModelChanged() {
    modelDirty = true;
    if (!publishModel()) {
        UiManager_showRuntimeToast("PREVIEW FAILED", "LIVE MODEL SYNC ERROR");
    }
}

void markTxChanged() {
    txDirty = true;
    BatterySafety_configure(workingTx);
}

const char *voltageOptions(bool low) {
    static char lowOptions[176] = "";
    static char criticalOptions[200] = "";
    char *options = low ? lowOptions : criticalOptions;
    const size_t capacity = low ? sizeof(lowOptions) : sizeof(criticalOptions);
    if (options[0] != '\0') return options;
    const uint16_t first = low
        ? SourceTxDefaults::BATTERY_LOW_MIN_MV_PER_CELL
        : SourceTxDefaults::BATTERY_CRITICAL_MIN_MV_PER_CELL;
    const uint16_t last = low
        ? SourceTxDefaults::BATTERY_LOW_MAX_MV_PER_CELL
        : SourceTxDefaults::BATTERY_CRITICAL_MAX_MV_PER_CELL;
    size_t used = 0;
    for (uint16_t mv = first; mv <= last;
         mv += SourceTxDefaults::BATTERY_THRESHOLD_STEP_MV) {
        const int written = snprintf(
            options + used,
            capacity - used,
            "%s%u.%02u V",
            mv == first ? "" : "\n",
            mv / 1000,
            (mv % 1000) / 10
        );
        if (written < 0 || (size_t)written >= capacity - used) break;
        used += (size_t)written;
    }
    return options;
}

void showTxTab() {
    const BatterySafetySnapshot battery = BatterySafety_snapshot();
    static char labels[TX_ROW_COUNT][48];
    static const char *items[TX_ROW_COUNT];
    if (battery.sensorOk) {
        snprintf(labels[0], sizeof(labels[0]),
            "TX BATTERY  %.2f V  / %u%%", battery.voltage, battery.percent);
    } else snprintf(labels[0], sizeof(labels[0]), "TX BATTERY  --.-- V");
    snprintf(labels[1], sizeof(labels[1]), "CELL COUNT");
    snprintf(labels[2], sizeof(labels[2]), "WARNINGS");
    snprintf(labels[3], sizeof(labels[3]), "LOW LIMIT");
    snprintf(labels[4], sizeof(labels[4]), "CRITICAL LIMIT");
    for (int row = 0; row < TX_ROW_COUNT; row++) items[row] = labels[row];

    const int typeOption = workingTx.batteryType == BATTERY_TYPE_AUTO
        ? 0 : (int)workingTx.batteryType + 1;
    const UiInlineDropdownSpec dropdowns[] = {
        {1, "AUTO\n1S\n2S\n3S", typeOption,
            UI_TX_BATTERY_TYPE_BASE, 130},
        {2, "OFF\nON", workingTx.batteryWarningsEnabled ? 1 : 0,
            UI_TX_BATTERY_WARNINGS_BASE, 120},
        {3, voltageOptions(true), constrain(
            ((int)workingTx.batteryLowMvPerCell -
             SourceTxDefaults::BATTERY_LOW_MIN_MV_PER_CELL) /
                SourceTxDefaults::BATTERY_THRESHOLD_STEP_MV,
            0, 14),
            UI_TX_BATTERY_LOW_BASE, 145},
        {4, voltageOptions(false), constrain(
            ((int)workingTx.batteryCriticalMvPerCell -
             SourceTxDefaults::BATTERY_CRITICAL_MIN_MV_PER_CELL) /
                SourceTxDefaults::BATTERY_THRESHOLD_STEP_MV,
            0, 16),
            UI_TX_BATTERY_CRITICAL_BASE, 145}
    };
    static const char *const tabs[] = {"TX BATTERY", "RX BATTERY"};
    UiManager_showTabbedMenuWithDropdowns(
        "BATTERY SETTINGS", tabs, 2, TAB_TX, -1,
        items, TX_ROW_COUNT, selectedRows[TAB_TX], footer,
        dropdowns, 4
    );
}

void showRxTab() {
    TelemetryState telemetry;
    const bool valid = readTelemetry(telemetry);
    const uint32_t correctedMv = valid
        ? RxBatteryCalibration::correctedMillivolts(
            telemetry.receiverVoltageMv, workingModel.rxBattery)
        : 0;
    const bool cellsResolved =
        workingModel.rxBattery.cellCount != RX_BATTERY_CELLS_AUTO;
    const uint8_t percent = valid && cellsResolved
        ? RxBatteryCalibration::estimatedPercent(correctedMv, workingModel.rxBattery)
        : 0;
    static char labels[RX_ROW_COUNT][56];
    static const char *items[RX_ROW_COUNT];
    if (valid) {
        if (cellsResolved) {
            snprintf(labels[0], sizeof(labels[0]),
                "RX BATTERY  %.2f V  / %u%%",
                correctedMv / 1000.0f, percent);
        } else {
            snprintf(labels[0], sizeof(labels[0]),
                "RX BATTERY  %.2f V  / SELECT CELLS",
                correctedMv / 1000.0f);
        }
        snprintf(labels[1], sizeof(labels[1]),
            "REPORTED %.2f V  / %.2f A",
            telemetry.receiverVoltageMv / 1000.0f,
            telemetry.receiverCurrentMa / 1000.0f);
    } else {
        snprintf(labels[0], sizeof(labels[0]), "RX BATTERY  --.-- V");
        snprintf(labels[1], sizeof(labels[1]), "REPORTED  --.-- V");
    }
    snprintf(labels[2], sizeof(labels[2]), "CELL COUNT");
    snprintf(labels[3], sizeof(labels[3]), "WARNINGS");
    snprintf(labels[4], sizeof(labels[4]), "LOW LIMIT");
    snprintf(labels[5], sizeof(labels[5]), "CRITICAL LIMIT");
    snprintf(labels[6], sizeof(labels[6]), "CALIBRATE RX VOLTAGE");
    snprintf(labels[7], sizeof(labels[7]), "RESET RX CALIBRATION");
    for (int row = 0; row < RX_ROW_COUNT; row++) items[row] = labels[row];

    const UiInlineDropdownSpec dropdowns[] = {
        {2, "AUTO\n1S\n2S\n3S\n4S\n5S\n6S\n7S\n8S",
            (int)workingModel.rxBattery.cellCount,
            UI_RX_BATTERY_CELLS_BASE, 130},
        {3, "OFF\nON", workingModel.rxBattery.warningsEnabled ? 1 : 0,
            UI_RX_BATTERY_WARNINGS_BASE, 120},
        {4, voltageOptions(true), constrain(
            ((int)workingModel.rxBattery.lowMvPerCell -
             SourceTxDefaults::BATTERY_LOW_MIN_MV_PER_CELL) /
                SourceTxDefaults::BATTERY_THRESHOLD_STEP_MV,
            0, 14),
            UI_RX_BATTERY_LOW_BASE, 145},
        {5, voltageOptions(false), constrain(
            ((int)workingModel.rxBattery.criticalMvPerCell -
             SourceTxDefaults::BATTERY_CRITICAL_MIN_MV_PER_CELL) /
                SourceTxDefaults::BATTERY_THRESHOLD_STEP_MV,
            0, 16),
            UI_RX_BATTERY_CRITICAL_BASE, 145}
    };
    static const char *const tabs[] = {"TX BATTERY", "RX BATTERY"};
    UiManager_showTabbedMenuWithDropdowns(
        "BATTERY SETTINGS", tabs, 2, TAB_RX, -1,
        items, RX_ROW_COUNT, selectedRows[TAB_RX], footer,
        dropdowns, 4
    );
}

void showSettings() {
    if (selectedTab == TAB_TX) showTxTab();
    else showRxTab();
}

void openCalibration() {
    TelemetryState telemetry;
    if (!readTelemetry(telemetry)) {
        snprintf(footer, sizeof(footer), "WAITING FOR LIVE RX VOLTAGE");
        redraw();
        return;
    }
    calibrationReportedMv = telemetry.receiverVoltageMv;
    calibrationMeasuredMv = RxBatteryCalibration::correctedMillivolts(
        calibrationReportedMv, workingModel.rxBattery);
    selectedField = 0;
    valueKind = VALUE_RX_CALIBRATION;
    navigate(SCREEN_RX_POWER_VALUE_EDIT);
}

void showValueEditor() {
    static char values[3][12];
    UiValueEditorField fields[3];
    snprintf(values[0], sizeof(values[0]), "%lu",
        (unsigned long)(calibrationMeasuredMv / 1000UL));
    snprintf(values[1], sizeof(values[1]), "%lu",
        (unsigned long)((calibrationMeasuredMv / 100UL) % 10UL));
    snprintf(values[2], sizeof(values[2]), "%lu",
        (unsigned long)((calibrationMeasuredMv / 10UL) % 10UL));
    fields[0] = {"MATCH MULTIMETER VOLTS", values[0], 0, false};
    fields[1] = {"TENTHS", values[1], 0, false};
    fields[2] = {"HUNDREDTHS", values[2], 0, false};
    char context[40];
    snprintf(context, sizeof(context), "REPORTED %.2f V",
        calibrationReportedMv / 1000.0f);
    const UiValueEditorActions actions = {"-", "APPLY", "+"};
    UiManager_showValueEditor(
        "RX CALIBRATION", context, fields, 3, selectedField, actions);
}

void adjustCalibration(int direction) {
    int32_t volts = calibrationMeasuredMv / 1000UL;
    int32_t tenths = (calibrationMeasuredMv / 100UL) % 10UL;
    int32_t hundredths = (calibrationMeasuredMv / 10UL) % 10UL;
    if (selectedField == 0) volts = constrain(volts + direction, 1, 60);
    else if (selectedField == 1) tenths = (tenths + direction + 10) % 10;
    else hundredths = (hundredths + direction + 10) % 10;
    calibrationMeasuredMv =
        (uint32_t)(volts * 1000 + tenths * 100 + hundredths * 10);
    char value[12];
    snprintf(value, sizeof(value), "%lu",
        (unsigned long)(calibrationMeasuredMv / 1000UL));
    UiManager_updateValueEditorField(0, value);
    snprintf(value, sizeof(value), "%lu",
        (unsigned long)((calibrationMeasuredMv / 100UL) % 10UL));
    UiManager_updateValueEditorField(1, value);
    snprintf(value, sizeof(value), "%lu",
        (unsigned long)((calibrationMeasuredMv / 10UL) % 10UL));
    UiManager_updateValueEditorField(2, value);
}

void applyCalibration() {
    workingModel.rxBattery.voltageScalePermille =
        RxBatteryCalibration::scaleForMeasurement(
            calibrationReportedMv, calibrationMeasuredMv);
    markModelChanged();
    snprintf(footer, sizeof(footer), "RX VOLTAGE CALIBRATED");
    valueKind = VALUE_NONE;
    navigate(SCREEN_RX_POWER_SETTINGS);
}

void selectTab(BatteryTab tab) {
    if (tab == selectedTab) return;
    selectedTab = tab;
    footer[0] = '\0';
    redraw();
}

void activateRow(int row) {
    selectedRows[selectedTab] = row;
    if (selectedTab == TAB_TX) {
        if (row >= 1 && row <= 4) UiTabbedMenuView_openDropdownForItem(row);
    } else {
        if (row >= 2 && row <= 5) UiTabbedMenuView_openDropdownForItem(row);
        else if (row == 6) openCalibration();
        else if (row == 7) {
            workingModel.rxBattery.voltageScalePermille = 1000;
            markModelChanged();
            snprintf(footer, sizeof(footer), "RX VOLTAGE CORRECTION RESET");
            redraw();
        }
    }
}

void open(BatteryTab tab, UiScreen destination) {
    loadWorking();
    selectedTab = tab;
    selectedRows[TAB_TX] = 1;
    selectedRows[TAB_RX] = 2;
    returnScreen = destination;
    valueKind = VALUE_NONE;
    selectedField = 0;
    footer[0] = '\0';
    lastRefreshMs = 0;
    navigate(SCREEN_RX_POWER_SETTINGS);
}

}  // namespace

void RxPowerEditor_begin(
    RxPowerEditor_NavigateFn navigateCallback,
    RxPowerEditor_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

void RxPowerEditor_open() { RxPowerEditor_openRx(); }
void RxPowerEditor_openRx() { open(TAB_RX, SCREEN_DASHBOARD); }
void RxPowerEditor_openRxFrom(UiScreen returnDestination) {
    open(TAB_RX, returnDestination);
}
void RxPowerEditor_openTx() { open(TAB_TX, SCREEN_SETTINGS_TRANSMITTER); }
void RxPowerEditor_openTxFrom(UiScreen returnDestination) {
    open(TAB_TX, returnDestination);
}

bool RxPowerEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_RX_POWER_SETTINGS ||
        screen == SCREEN_RX_POWER_VALUE_EDIT;
}

void RxPowerEditor_render(UiScreen screen) {
    if (screen == SCREEN_RX_POWER_SETTINGS) showSettings();
    else if (screen == SCREEN_RX_POWER_VALUE_EDIT) showValueEditor();
}

void RxPowerEditor_handleBack(UiScreen screen) {
    if (screen == SCREEN_RX_POWER_VALUE_EDIT) {
        valueKind = VALUE_NONE;
        navigate(SCREEN_RX_POWER_SETTINGS);
    } else saveAndClose();
}

void RxPowerEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (left) {
        RxPowerEditor_handleBack(screen);
        return;
    }
    if (screen == SCREEN_RX_POWER_VALUE_EDIT) {
        if (right) selectedField = (selectedField + 1) % 3;
        else if (up) adjustCalibration(1);
        else if (down) adjustCalibration(-1);
        else if (mid) applyCalibration();
        if (right) redraw();
        return;
    }
    if (right) {
        selectTab(selectedTab == TAB_TX ? TAB_RX : TAB_TX);
        return;
    }
    int &selected = selectedRows[selectedTab];
    if (up) selected = selected <= 0 ? rowCount() - 1 : selected - 1;
    else if (down) selected = selected >= rowCount() - 1 ? 0 : selected + 1;
    if (up || down) redraw();
    else if (mid) activateRow(selected);
}

void RxPowerEditor_handleTouch(UiScreen screen, int itemOrAction) {
    if (screen == SCREEN_RX_POWER_VALUE_EDIT) {
        if (itemOrAction >= 0 && itemOrAction < 3) selectedField = itemOrAction;
        else if (itemOrAction == UI_VALUE_ACTION_DECREMENT) adjustCalibration(-1);
        else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) adjustCalibration(1);
        else if (itemOrAction == UI_VALUE_ACTION_SAVE) applyCalibration();
        return;
    }
    if (itemOrAction >= UI_TABBED_MENU_ACTION_TAB_BASE &&
        itemOrAction < UI_TABBED_MENU_ACTION_TAB_BASE + 2) {
        selectTab((BatteryTab)(itemOrAction - UI_TABBED_MENU_ACTION_TAB_BASE));
        return;
    }
    if (itemOrAction >= UI_TX_BATTERY_TYPE_BASE &&
        itemOrAction < UI_TX_BATTERY_TYPE_BASE + 4) {
        const int option = itemOrAction - UI_TX_BATTERY_TYPE_BASE;
        workingTx.batteryType = option == 0
            ? BATTERY_TYPE_AUTO : (BatteryType)(option - 1);
        markTxChanged(); redraw(); return;
    }
    if (itemOrAction >= UI_TX_BATTERY_WARNINGS_BASE &&
        itemOrAction < UI_TX_BATTERY_WARNINGS_BASE + 2) {
        workingTx.batteryWarningsEnabled =
            itemOrAction - UI_TX_BATTERY_WARNINGS_BASE == 1;
        markTxChanged(); redraw(); return;
    }
    if (itemOrAction >= UI_TX_BATTERY_LOW_BASE &&
        itemOrAction < UI_TX_BATTERY_LOW_BASE + 15) {
        workingTx.batteryLowMvPerCell = (uint16_t)(
            SourceTxDefaults::BATTERY_LOW_MIN_MV_PER_CELL +
            (itemOrAction - UI_TX_BATTERY_LOW_BASE) *
                SourceTxDefaults::BATTERY_THRESHOLD_STEP_MV);
        if (workingTx.batteryCriticalMvPerCell >= workingTx.batteryLowMvPerCell)
            workingTx.batteryCriticalMvPerCell =
                workingTx.batteryLowMvPerCell -
                SourceTxDefaults::BATTERY_THRESHOLD_STEP_MV;
        markTxChanged(); redraw(); return;
    }
    if (itemOrAction >= UI_TX_BATTERY_CRITICAL_BASE &&
        itemOrAction < UI_TX_BATTERY_CRITICAL_BASE + 17) {
        workingTx.batteryCriticalMvPerCell = (uint16_t)(
            SourceTxDefaults::BATTERY_CRITICAL_MIN_MV_PER_CELL +
            (itemOrAction - UI_TX_BATTERY_CRITICAL_BASE) *
                SourceTxDefaults::BATTERY_THRESHOLD_STEP_MV);
        if (workingTx.batteryLowMvPerCell <= workingTx.batteryCriticalMvPerCell)
            workingTx.batteryLowMvPerCell =
                workingTx.batteryCriticalMvPerCell +
                SourceTxDefaults::BATTERY_THRESHOLD_STEP_MV;
        markTxChanged(); redraw(); return;
    }
    if (itemOrAction >= UI_RX_BATTERY_CELLS_BASE &&
        itemOrAction < UI_RX_BATTERY_CELLS_BASE + 9) {
        workingModel.rxBattery.cellCount = (RxBatteryCellCount)(
            itemOrAction - UI_RX_BATTERY_CELLS_BASE);
        markModelChanged(); redraw(); return;
    }
    if (itemOrAction >= UI_RX_BATTERY_WARNINGS_BASE &&
        itemOrAction < UI_RX_BATTERY_WARNINGS_BASE + 2) {
        workingModel.rxBattery.warningsEnabled =
            itemOrAction - UI_RX_BATTERY_WARNINGS_BASE == 1;
        markModelChanged(); redraw(); return;
    }
    if (itemOrAction >= UI_RX_BATTERY_LOW_BASE &&
        itemOrAction < UI_RX_BATTERY_LOW_BASE + 15) {
        workingModel.rxBattery.lowMvPerCell = (uint16_t)(
            SourceTxDefaults::BATTERY_LOW_MIN_MV_PER_CELL +
            (itemOrAction - UI_RX_BATTERY_LOW_BASE) *
                SourceTxDefaults::BATTERY_THRESHOLD_STEP_MV);
        if (workingModel.rxBattery.criticalMvPerCell >=
            workingModel.rxBattery.lowMvPerCell)
            workingModel.rxBattery.criticalMvPerCell =
                workingModel.rxBattery.lowMvPerCell -
                SourceTxDefaults::BATTERY_THRESHOLD_STEP_MV;
        markModelChanged(); redraw(); return;
    }
    if (itemOrAction >= UI_RX_BATTERY_CRITICAL_BASE &&
        itemOrAction < UI_RX_BATTERY_CRITICAL_BASE + 17) {
        workingModel.rxBattery.criticalMvPerCell = (uint16_t)(
            SourceTxDefaults::BATTERY_CRITICAL_MIN_MV_PER_CELL +
            (itemOrAction - UI_RX_BATTERY_CRITICAL_BASE) *
                SourceTxDefaults::BATTERY_THRESHOLD_STEP_MV);
        if (workingModel.rxBattery.lowMvPerCell <=
            workingModel.rxBattery.criticalMvPerCell)
            workingModel.rxBattery.lowMvPerCell =
                workingModel.rxBattery.criticalMvPerCell +
                SourceTxDefaults::BATTERY_THRESHOLD_STEP_MV;
        markModelChanged(); redraw(); return;
    }
    if (itemOrAction >= 0 && itemOrAction < rowCount()) activateRow(itemOrAction);
}

void RxPowerEditor_handleFocus(UiScreen screen, int itemIndex) {
    if (screen == SCREEN_RX_POWER_SETTINGS &&
        itemIndex >= 0 && itemIndex < rowCount()) {
        selectedRows[selectedTab] = itemIndex;
    } else if (screen == SCREEN_RX_POWER_VALUE_EDIT &&
        itemIndex >= 0 && itemIndex < 3) selectedField = itemIndex;
}

void RxPowerEditor_update(UiScreen screen) {
    if (screen != SCREEN_RX_POWER_SETTINGS) return;
    const uint32_t now = millis();
    if (now - lastRefreshMs < 500) return;
    lastRefreshMs = now;
    if (selectedTab == TAB_TX) {
        const BatterySafetySnapshot battery = BatterySafety_snapshot();
        char text[48];
        if (battery.sensorOk) snprintf(text, sizeof(text),
            "TX BATTERY  %.2f V  / %u%%", battery.voltage, battery.percent);
        else snprintf(text, sizeof(text), "TX BATTERY  --.-- V");
        UiManager_updateTabbedMenuItemText(0, text);
        return;
    }
    TelemetryState telemetry;
    const bool valid = readTelemetry(telemetry);
    char corrected[56];
    char reported[56];
    if (valid) {
        const uint32_t mv = RxBatteryCalibration::correctedMillivolts(
            telemetry.receiverVoltageMv, workingModel.rxBattery);
        if (workingModel.rxBattery.cellCount == RX_BATTERY_CELLS_AUTO) {
            snprintf(corrected, sizeof(corrected),
                "RX BATTERY  %.2f V  / SELECT CELLS", mv / 1000.0f);
        } else {
            const uint8_t percent = RxBatteryCalibration::estimatedPercent(
                mv, workingModel.rxBattery);
            snprintf(corrected, sizeof(corrected),
                "RX BATTERY  %.2f V  / %u%%", mv / 1000.0f, percent);
        }
        snprintf(reported, sizeof(reported), "REPORTED %.2f V  / %.2f A",
            telemetry.receiverVoltageMv / 1000.0f,
            telemetry.receiverCurrentMa / 1000.0f);
    } else {
        snprintf(corrected, sizeof(corrected), "RX BATTERY  --.-- V");
        snprintf(reported, sizeof(reported), "REPORTED  --.-- V");
    }
    UiManager_updateTabbedMenuItemText(0, corrected);
    UiManager_updateTabbedMenuItemText(1, reported);
}
