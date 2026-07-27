#include "TransmitterSettingsEditor.h"

#include "BatterySafety.h"
#include "ModelManager.h"
#include "TransmitterSettingsView.h"
#include "UiValueEditorView.h"
#include "AlertCenter.h"
#include "DisplayController.h"
#include "UiGlobalActions.h"
#include "UiManager.h"
#include "SystemSettingsEditor.h"

namespace {

TransmitterSettingsEditor_NavigateFn navigateFn = nullptr;
TransmitterSettingsEditor_RedrawFn redrawFn = nullptr;
TransmitterSettings working;
int selected = 0;
int lastListIndex = 0;
TransmitterValueKind valueKind = TX_VALUE_NONE;
UiScreen valueReturnScreen = SCREEN_TX_BATTERY_SETTINGS;
bool dirty = false;

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

void loadWorking() {
    working = BatterySafety_settings();
    dirty = false;
}

void openValue(TransmitterValueKind kind, UiScreen returnScreen) {
    valueKind = kind;
    valueReturnScreen = returnScreen;
    navigate(
        returnScreen == SCREEN_TX_DISPLAY_SETTINGS
            ? SCREEN_TX_DISPLAY_VALUE_EDIT
            : SCREEN_TX_BATTERY_VALUE_EDIT
    );
}

void activateBatteryRow(int row) {
    if (row == 0) openValue(TX_VALUE_BATTERY_TYPE, SCREEN_TX_BATTERY_SETTINGS);
    else if (row == 1) openValue(TX_VALUE_WARNINGS_ENABLED, SCREEN_TX_BATTERY_SETTINGS);
    else if (row == 2) openValue(TX_VALUE_LOW_THRESHOLD, SCREEN_TX_BATTERY_SETTINGS);
    else if (row == 3) openValue(TX_VALUE_CRITICAL_THRESHOLD, SCREEN_TX_BATTERY_SETTINGS);
}

void activateDisplayRow(int row) {
    if (row == 0) {
        openValue(TX_VALUE_DISPLAY_BRIGHTNESS, SCREEN_TX_DISPLAY_SETTINGS);
    } else if (row == 1) {
        openValue(TX_VALUE_DISPLAY_TIMEOUT, SCREEN_TX_DISPLAY_SETTINGS);
    }
}

void saveAndReturn(UiScreen screen) {
    if (dirty) {
        ModelManager_saveTransmitterSettings(working);
        BatterySafety_configure(working);
        if (screen == SCREEN_TX_DISPLAY_SETTINGS) {
            DisplayController_configure(working);
        }
        dirty = false;
    }
    navigate(SCREEN_SETTINGS_TRANSMITTER);
}

void adjustDisplayTimeout(int direction) {
    constexpr uint8_t values[] = {0, 1, 2, 5, 10};
    int index = 3;
    for (int i = 0; i < 5; i++) {
        if (working.displayTimeoutMinutes == values[i]) index = i;
    }
    index += direction;
    if (index < 0) index = 4;
    if (index > 4) index = 0;
    working.displayTimeoutMinutes = values[index];
}

void adjustValue(int direction) {
    if (valueKind == TX_VALUE_BATTERY_TYPE) {
        int type = (int)working.batteryType + direction;
        if (type < BATTERY_TYPE_1S) type = BATTERY_TYPE_AUTO;
        if (type > BATTERY_TYPE_AUTO) type = BATTERY_TYPE_1S;
        working.batteryType = (BatteryType)type;
    } else if (valueKind == TX_VALUE_WARNINGS_ENABLED) {
        working.batteryWarningsEnabled = !working.batteryWarningsEnabled;
    } else if (valueKind == TX_VALUE_LOW_THRESHOLD) {
        const int minimum = working.batteryCriticalMvPerCell + 50;
        working.batteryLowMvPerCell = (uint16_t)constrain(
            (int)working.batteryLowMvPerCell + direction * 50,
            minimum,
            4000
        );
    } else if (valueKind == TX_VALUE_CRITICAL_THRESHOLD) {
        const int maximum = working.batteryLowMvPerCell - 50;
        working.batteryCriticalMvPerCell = (uint16_t)constrain(
            (int)working.batteryCriticalMvPerCell + direction * 50,
            3000,
            maximum
        );
    } else if (valueKind == TX_VALUE_DISPLAY_BRIGHTNESS) {
        working.displayBrightnessPercent = (uint8_t)constrain(
            (int)working.displayBrightnessPercent + direction * 10,
            20,
            100
        );
        DisplayController_configure(working);
    } else if (valueKind == TX_VALUE_DISPLAY_TIMEOUT) {
        adjustDisplayTimeout(direction);
        // Display settings are presented as live controls. Apply the new
        // inactivity policy immediately; persistence still happens once when
        // the editor is closed, avoiding repeated NVS writes while tapping.
        DisplayController_configure(working);
    }
    dirty = true;
    redraw();
}

void openFactoryResetConfirmation() {
    selected = 1;
    navigate(SCREEN_TX_FACTORY_RESET_CONFIRM);
}

void activateAboutAction() {
    if (selected == 0) {
        SystemSettingsEditor_openUpdateFromAbout();
    } else {
        openFactoryResetConfirmation();
    }
}

void performFactoryReset() {
    UiManager_showPage(
        "FACTORY RESET",
        "#FF6673 FACTORY RESET#\nRESETTING RADIO STORAGE...\n#718099 PLEASE WAIT#"
    );
    lv_timer_handler();
    lv_refr_now(nullptr);
    if (ModelManager_factoryReset()) {
        delay(120);
        ESP.restart();
        return;
    }
    navigate(SCREEN_TX_ABOUT);
}

}  // namespace

void TransmitterSettingsEditor_begin(
    TransmitterSettingsEditor_NavigateFn navigateCallback,
    TransmitterSettingsEditor_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

bool TransmitterSettingsEditor_ownsScreen(UiScreen screen) {
    return
        screen == SCREEN_TX_BATTERY_SETTINGS ||
        screen == SCREEN_TX_BATTERY_VALUE_EDIT ||
        screen == SCREEN_TX_DISPLAY_SETTINGS ||
        screen == SCREEN_TX_DISPLAY_VALUE_EDIT ||
        screen == SCREEN_TX_DIAGNOSTICS ||
        screen == SCREEN_TX_ALERT_HISTORY ||
        screen == SCREEN_TX_ABOUT ||
        screen == SCREEN_TX_FACTORY_RESET_CONFIRM;
}

bool TransmitterSettingsEditor_openFromList(int itemIndex) {
    UiScreen destination;
    if (itemIndex == 7) destination = SCREEN_TX_BATTERY_SETTINGS;
    else if (itemIndex == 8) destination = SCREEN_TX_DISPLAY_SETTINGS;
    else if (itemIndex == 9) destination = SCREEN_TX_DIAGNOSTICS;
    else if (itemIndex == 10) destination = SCREEN_TX_ALERT_HISTORY;
    else if (itemIndex == 11) destination = SCREEN_TX_ABOUT;
    else return false;
    lastListIndex = itemIndex;
    selected = 0;
    if (
        destination == SCREEN_TX_BATTERY_SETTINGS ||
        destination == SCREEN_TX_DISPLAY_SETTINGS
    ) loadWorking();
    navigate(destination);
    return true;
}

int TransmitterSettingsEditor_lastListIndex() {
    return lastListIndex;
}

void TransmitterSettingsEditor_render(UiScreen screen) {
    if (screen == SCREEN_TX_BATTERY_SETTINGS) {
        TransmitterSettingsView_showBattery(working, selected);
    } else if (screen == SCREEN_TX_BATTERY_VALUE_EDIT) {
        TransmitterSettingsView_showValue(working, valueKind);
    } else if (screen == SCREEN_TX_DISPLAY_SETTINGS) {
        TransmitterSettingsView_showDisplay(working, selected);
    } else if (screen == SCREEN_TX_DISPLAY_VALUE_EDIT) {
        TransmitterSettingsView_showValue(working, valueKind);
    } else if (screen == SCREEN_TX_DIAGNOSTICS) {
        TransmitterSettingsView_showDiagnostics();
    } else if (screen == SCREEN_TX_ALERT_HISTORY) {
        TransmitterSettingsView_showAlertHistory(selected);
    } else if (screen == SCREEN_TX_ABOUT) {
        UiManager_showAbout(selected);
    } else if (screen == SCREEN_TX_FACTORY_RESET_CONFIRM) {
        UiManager_showAbout(1);
        UiManager_showConfirmation(
            "FACTORY RESET",
            "ARE YOU SURE YOU WANT TO RESET?\n"
            "ALL SETTINGS AND CONFIGURATIONS WILL BE ERASED.",
            "RESET",
            true,
            true
        );
    }
}

void TransmitterSettingsEditor_handleBack(UiScreen screen) {
    if (
        screen == SCREEN_TX_BATTERY_VALUE_EDIT ||
        screen == SCREEN_TX_DISPLAY_VALUE_EDIT
    ) {
        navigate(valueReturnScreen);
    } else if (screen == SCREEN_TX_FACTORY_RESET_CONFIRM) {
        UiManager_hideConfirmation();
        navigate(SCREEN_TX_ABOUT);
    } else if (
        screen == SCREEN_TX_BATTERY_SETTINGS ||
        screen == SCREEN_TX_DISPLAY_SETTINGS
    ) {
        saveAndReturn(screen);
    } else {
        navigate(SCREEN_SETTINGS_TRANSMITTER);
    }
}

void TransmitterSettingsEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (left) {
        TransmitterSettingsEditor_handleBack(screen);
        return;
    }
    if (
        screen == SCREEN_TX_BATTERY_VALUE_EDIT ||
        screen == SCREEN_TX_DISPLAY_VALUE_EDIT
    ) {
        if (up || right) adjustValue(1);
        else if (down) adjustValue(-1);
        else if (mid) {
            navigate(valueReturnScreen);
        }
        return;
    }
    if (screen == SCREEN_TX_ALERT_HISTORY) {
        const int historyCount = AlertCenter_historyCount();
        const int count = historyCount == 0 ? 1 : historyCount + 1;
        if (up) selected = selected <= 0 ? count - 1 : selected - 1;
        else if (down) selected = selected >= count - 1 ? 0 : selected + 1;
        if (up || down) redraw();
        else if ((mid || right) && historyCount > 0 && selected == historyCount) {
            AlertCenter_clearResolvedHistory();
            selected = 0;
            redraw();
        }
        return;
    }
    if (screen == SCREEN_TX_ABOUT) {
        if (up || down) selected = selected == 0 ? 1 : 0;
        if (up || down) redraw();
        else if (mid || right) activateAboutAction();
        return;
    }
    if (screen == SCREEN_TX_FACTORY_RESET_CONFIRM) {
        if (mid || right) performFactoryReset();
        return;
    }
    if (screen == SCREEN_TX_DISPLAY_SETTINGS) {
        if (up) selected = selected <= 0 ? 1 : selected - 1;
        else if (down) selected = selected >= 1 ? 0 : selected + 1;
        if (up || down) redraw();
        else if (mid || right) activateDisplayRow(selected);
        return;
    }
    if (screen != SCREEN_TX_BATTERY_SETTINGS) return;
    if (up) selected = selected <= 0 ? 3 : selected - 1;
    else if (down) selected = selected >= 3 ? 0 : selected + 1;
    if (up || down) redraw();
    else if (mid || right) activateBatteryRow(selected);
}

void TransmitterSettingsEditor_handleTouch(
    UiScreen screen,
    int itemOrAction
) {
    if (itemOrAction == UI_GLOBAL_ACTION_SAVE) {
        if (
            screen == SCREEN_TX_BATTERY_SETTINGS ||
            screen == SCREEN_TX_DISPLAY_SETTINGS
        ) {
            saveAndReturn(screen);
        }
        return;
    }
    if (screen == SCREEN_TX_ABOUT) {
        if (itemOrAction >= 0 && itemOrAction < 2) {
            selected = itemOrAction;
            activateAboutAction();
        }
        return;
    }
    if (screen == SCREEN_TX_FACTORY_RESET_CONFIRM) {
        if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CONFIRM) {
            performFactoryReset();
        } else if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CANCEL) {
            UiManager_hideConfirmation();
            navigate(SCREEN_TX_ABOUT);
        }
        return;
    }
    if (
        screen == SCREEN_TX_BATTERY_VALUE_EDIT ||
        screen == SCREEN_TX_DISPLAY_VALUE_EDIT
    ) {
        if (itemOrAction == UI_VALUE_ACTION_DECREMENT) adjustValue(-1);
        else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) adjustValue(1);
        else if (itemOrAction == UI_VALUE_ACTION_SAVE) {
            navigate(valueReturnScreen);
        }
        return;
    }
    if (screen == SCREEN_TX_BATTERY_SETTINGS && itemOrAction >= 0) {
        selected = itemOrAction;
        activateBatteryRow(selected);
    } else if (screen == SCREEN_TX_DISPLAY_SETTINGS && itemOrAction >= 0) {
        selected = itemOrAction;
        activateDisplayRow(selected);
    } else if (screen == SCREEN_TX_ALERT_HISTORY && itemOrAction >= 0) {
        const int historyCount = AlertCenter_historyCount();
        if (historyCount > 0 && itemOrAction == historyCount) {
            AlertCenter_clearResolvedHistory();
            selected = 0;
            redraw();
        }
    }
}

void TransmitterSettingsEditor_handleFocus(UiScreen screen, int itemIndex) {
    int count = 0;
    if (screen == SCREEN_TX_BATTERY_SETTINGS) count = 4;
    else if (screen == SCREEN_TX_DISPLAY_SETTINGS) count = 2;
    else if (screen == SCREEN_TX_ALERT_HISTORY) {
        const int historyCount = AlertCenter_historyCount();
        count = historyCount == 0 ? 1 : historyCount + 1;
    } else if (screen == SCREEN_TX_ABOUT) count = 2;
    if (itemIndex >= 0 && itemIndex < count) selected = itemIndex;
}
