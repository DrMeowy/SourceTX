#include "TelemetrySettingsEditor.h"

#include <stdio.h>

#include "BatterySafety.h"
#include "ModelManager.h"
#include "SharedState.h"
#include "TransmitterMenuIds.h"
#include "TelemetryUnits.h"
#include "UiManager.h"
#include "UiMenuView.h"

namespace {

constexpr int ITEM_COUNT = 9;
constexpr int ACTION_MASTER = 13000;
constexpr int ACTION_UNITS = 13010;
constexpr int ACTION_LQ = 13020;
constexpr int ACTION_DELAY = 13030;
constexpr int ACTION_TEMP = 13040;
constexpr int ACTION_CURRENT = 13050;
constexpr int ACTION_CAPACITY = 13060;
constexpr int ACTION_RPM = 13070;
constexpr int ACTION_SPEED = 13080;

TelemetrySettingsEditor_NavigateFn navigateFn = nullptr;
TelemetrySettingsEditor_RedrawFn redrawFn = nullptr;
TransmitterSettings working;
bool loaded = false;
bool dirty = false;
int selected = 0;

void navigate(UiScreen screen) { if (navigateFn != nullptr) navigateFn(screen); }
void redraw() { if (redrawFn != nullptr) redrawFn(); }

void load() {
    working = BatterySafety_settings();
    loaded = true;
    dirty = false;
}

bool commit() {
    if (!dirty) return true;
    if (!ModelManager_saveTransmitterSettings(working)) {
        UiManager_showRuntimeToast(
            "SAVE FAILED",
            "TELEMETRY SETTINGS REMAIN UNSAVED"
        );
        return false;
    }
    BatterySafety_configure(working);
    dirty = false;
    return true;
}

int optionFor(const uint16_t *values, int count, uint16_t value) {
    for (int i = 0; i < count; i++) if (values[i] == value) return i;
    return 0;
}

void show() {
    static char labels[ITEM_COUNT][48];
    static const char *items[ITEM_COUNT];
    const TelemetryThresholdSettings &t = working.telemetryThresholds;
    snprintf(labels[0], sizeof(labels[0]), "TELEMETRY ALARMS  %s",
        working.telemetryAlarmsEnabled ? "ON" : "OFF");
    snprintf(labels[1], sizeof(labels[1]), "UNITS  %s",
        working.unitSystem == UNIT_SYSTEM_IMPERIAL ? "IMPERIAL" : "METRIC");
    snprintf(labels[2], sizeof(labels[2]), "LINK QUALITY  %u%%",
        working.telemetryLqWarningPercent);
    snprintf(labels[3], sizeof(labels[3]), "LINK LOSS DELAY  %.1fs",
        working.telemetryLossDelayMs / 1000.0f);
    snprintf(labels[4], sizeof(labels[4]), "TEMPERATURE  %s",
        t.temperatureEnabled ? "ENABLED" : "OFF");
    if (t.temperatureEnabled) {
        char temperature[18];
        TelemetryUnits::formatTemperature(
            t.maximumTemperatureC * 10,
            temperature,
            sizeof(temperature));
        snprintf(labels[4], sizeof(labels[4]),
            "TEMPERATURE  %s", temperature);
    }
    snprintf(labels[5], sizeof(labels[5]), "CURRENT  %s",
        t.currentEnabled ? "ENABLED" : "OFF");
    if (t.currentEnabled) snprintf(labels[5], sizeof(labels[5]),
        "CURRENT  %.1f A", t.maximumCurrentDeciA / 10.0f);
    snprintf(labels[6], sizeof(labels[6]), "CAPACITY  %s",
        t.capacityEnabled ? "ENABLED" : "OFF");
    if (t.capacityEnabled) snprintf(labels[6], sizeof(labels[6]),
        "CAPACITY  %u mAh", t.maximumCapacityMah);
    snprintf(labels[7], sizeof(labels[7]), "MOTOR RPM  %s",
        t.rpmEnabled ? "ENABLED" : "OFF");
    if (t.rpmEnabled) snprintf(labels[7], sizeof(labels[7]),
        "MOTOR RPM  %u", t.maximumRpmHundreds * 100U);
    snprintf(labels[8], sizeof(labels[8]), "GPS SPEED  %s",
        t.speedEnabled ? "ENABLED" : "OFF");
    if (t.speedEnabled) {
        if (working.unitSystem == UNIT_SYSTEM_IMPERIAL) {
            snprintf(labels[8], sizeof(labels[8]), "GPS SPEED  %.0f mph",
                t.maximumSpeedDeciKph * 0.0621371f);
        } else {
            snprintf(labels[8], sizeof(labels[8]), "GPS SPEED  %.0f km/h",
                t.maximumSpeedDeciKph / 10.0f);
        }
    }
    for (int row = 0; row < ITEM_COUNT; row++) items[row] = labels[row];

    static const uint16_t lqValues[] = {10, 15, 20, 25, 30};
    static const uint16_t delayValues[] = {500, 1000, 1500, 2000, 3000};
    static const uint16_t tempValues[] = {0, 50, 60, 70, 80, 90, 100};
    static const uint16_t currentValues[] = {0, 50, 100, 200, 300, 500, 1000};
    static const uint16_t capacityValues[] = {0, 1000, 2000, 3000, 4000, 5000, 10000};
    static const uint16_t rpmValues[] = {0, 100, 200, 300, 400, 500, 600};
    static const uint16_t speedValues[] = {0, 500, 800, 1000, 1200, 1500, 2000};
    const int tempSelection = t.temperatureEnabled
        ? optionFor(tempValues, 7, t.maximumTemperatureC) : 0;
    const int currentSelection = t.currentEnabled
        ? optionFor(currentValues, 7, t.maximumCurrentDeciA) : 0;
    const int capacitySelection = t.capacityEnabled
        ? optionFor(capacityValues, 7, t.maximumCapacityMah) : 0;
    const int rpmSelection = t.rpmEnabled
        ? optionFor(rpmValues, 7, t.maximumRpmHundreds) : 0;
    const int speedSelection = t.speedEnabled
        ? optionFor(speedValues, 7, t.maximumSpeedDeciKph) : 0;
    const UiInlineDropdownSpec dropdowns[] = {
        {0, "OFF\nON", working.telemetryAlarmsEnabled ? 1 : 0,
            ACTION_MASTER, 120},
        {1, "METRIC\nIMPERIAL", working.unitSystem, ACTION_UNITS, 160},
        {2, "10%\n15%\n20%\n25%\n30%",
            optionFor(lqValues, 5, working.telemetryLqWarningPercent),
            ACTION_LQ, 120},
        {3, "0.5s\n1.0s\n1.5s\n2.0s\n3.0s",
            optionFor(delayValues, 5, working.telemetryLossDelayMs),
            ACTION_DELAY, 120},
        {4, working.unitSystem == UNIT_SYSTEM_IMPERIAL
                ? "OFF\n122 F\n140 F\n158 F\n176 F\n194 F\n212 F"
                : "OFF\n50 C\n60 C\n70 C\n80 C\n90 C\n100 C",
            tempSelection, ACTION_TEMP, 140},
        {5, "OFF\n5 A\n10 A\n20 A\n30 A\n50 A\n100 A",
            currentSelection, ACTION_CURRENT, 140},
        {6, "OFF\n1000\n2000\n3000\n4000\n5000\n10000 mAh",
            capacitySelection, ACTION_CAPACITY, 150},
        {7, "OFF\n10000\n20000\n30000\n40000\n50000\n60000 RPM",
            rpmSelection, ACTION_RPM, 150},
        {8, working.unitSystem == UNIT_SYSTEM_IMPERIAL
                ? "OFF\n31\n50\n62\n75\n93\n124 mph"
                : "OFF\n50\n80\n100\n120\n150\n200 km/h",
            speedSelection, ACTION_SPEED, 150}
    };
    UiManager_showMenuListWithDropdowns(
        "TELEMETRY SETTINGS", "ALARMS / DISPLAY UNITS",
        items, ITEM_COUNT, selected,
        "ALARMS REQUIRE A FRESH VALID SENSOR VALUE",
        dropdowns, ITEM_COUNT);
}

void applyAction(int action) {
    static const uint16_t lqValues[] = {10, 15, 20, 25, 30};
    static const uint16_t delayValues[] = {500, 1000, 1500, 2000, 3000};
    static const uint16_t tempValues[] = {0, 50, 60, 70, 80, 90, 100};
    static const uint16_t currentValues[] = {0, 50, 100, 200, 300, 500, 1000};
    static const uint16_t capacityValues[] = {0, 1000, 2000, 3000, 4000, 5000, 10000};
    static const uint16_t rpmValues[] = {0, 100, 200, 300, 400, 500, 600};
    static const uint16_t speedValues[] = {0, 500, 800, 1000, 1200, 1500, 2000};
    TelemetryThresholdSettings &t = working.telemetryThresholds;
    if (action >= ACTION_MASTER && action < ACTION_MASTER + 2) {
        working.telemetryAlarmsEnabled = action != ACTION_MASTER;
    } else if (action >= ACTION_UNITS && action < ACTION_UNITS + 2) {
        working.unitSystem = (UnitSystem)(action - ACTION_UNITS);
    } else if (action >= ACTION_LQ && action < ACTION_LQ + 5) {
        working.telemetryLqWarningPercent = lqValues[action - ACTION_LQ];
    } else if (action >= ACTION_DELAY && action < ACTION_DELAY + 5) {
        working.telemetryLossDelayMs = delayValues[action - ACTION_DELAY];
    } else if (action >= ACTION_TEMP && action < ACTION_TEMP + 7) {
        const int option = action - ACTION_TEMP;
        t.temperatureEnabled = option != 0;
        if (option != 0) t.maximumTemperatureC = tempValues[option];
    } else if (action >= ACTION_CURRENT && action < ACTION_CURRENT + 7) {
        const int option = action - ACTION_CURRENT;
        t.currentEnabled = option != 0;
        if (option != 0) t.maximumCurrentDeciA = currentValues[option];
    } else if (action >= ACTION_CAPACITY && action < ACTION_CAPACITY + 7) {
        const int option = action - ACTION_CAPACITY;
        t.capacityEnabled = option != 0;
        if (option != 0) t.maximumCapacityMah = capacityValues[option];
    } else if (action >= ACTION_RPM && action < ACTION_RPM + 7) {
        const int option = action - ACTION_RPM;
        t.rpmEnabled = option != 0;
        if (option != 0) t.maximumRpmHundreds = rpmValues[option];
    } else if (action >= ACTION_SPEED && action < ACTION_SPEED + 7) {
        const int option = action - ACTION_SPEED;
        t.speedEnabled = option != 0;
        if (option != 0) t.maximumSpeedDeciKph = speedValues[option];
    } else return;
    dirty = true;
    redraw();
}

}  // namespace

void TelemetrySettingsEditor_begin(
    TelemetrySettingsEditor_NavigateFn navigateCallback,
    TelemetrySettingsEditor_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

bool TelemetrySettingsEditor_openFromTransmitterList(int itemIndex) {
    if (itemIndex != TX_MENU_TELEMETRY_SETTINGS) return false;
    load(); selected = 0; navigate(SCREEN_TX_TELEMETRY_SETTINGS); return true;
}

int TelemetrySettingsEditor_lastListIndex() { return TX_MENU_TELEMETRY_SETTINGS; }

bool TelemetrySettingsEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_TX_TELEMETRY_SETTINGS;
}

void TelemetrySettingsEditor_render(UiScreen) { if (!loaded) load(); show(); }

void TelemetrySettingsEditor_handleBack(UiScreen) {
    if (!commit()) return;
    loaded = false;
    navigate(SCREEN_SETTINGS_TRANSMITTER);
}

void TelemetrySettingsEditor_handleInput(
    UiScreen screen, bool left, bool right, bool up, bool down, bool mid
) {
    (void)screen;
    if (left) { TelemetrySettingsEditor_handleBack(screen); return; }
    if (up) selected = selected <= 0 ? ITEM_COUNT - 1 : selected - 1;
    else if (down) selected = selected >= ITEM_COUNT - 1 ? 0 : selected + 1;
    else if (right || mid) UiMenuView_openDropdownForItem(selected);
    else return;
    if (up || down) redraw();
}

void TelemetrySettingsEditor_handleTouch(UiScreen, int action) {
    if (action >= 0 && action < ITEM_COUNT) {
        selected = action;
        UiMenuView_openDropdownForItem(selected);
        return;
    }
    applyAction(action);
}

void TelemetrySettingsEditor_handleFocus(UiScreen, int itemIndex) {
    if (itemIndex >= 0 && itemIndex < ITEM_COUNT) selected = itemIndex;
}
