#include "SystemSettingsEditor.h"

#include "BatterySafety.h"
#include "ModelManager.h"
#include "TransmitterMenuIds.h"
#include "UiManager.h"
#include "UiThemeSettingsView.h"

namespace {

SystemSettingsEditor_NavigateFn navigateFn = nullptr;
SystemSettingsEditor_RedrawFn redrawFn = nullptr;
TransmitterSettings working;
UiAccentColor workingAccent = UI_ACCENT_BLUE;
int selected = 0;
int lastListIndex = 0;
bool dirty = false;

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

void loadWorking() {
    working = BatterySafety_settings();
    workingAccent = ModelManager_loadUiAccentColor();
    dirty = false;
}

void preview() {
    UiManager_applyTheme(working.themeMode, workingAccent);
    dirty = true;
}

void saveTheme() {
    if (dirty) {
        const bool settingsSaved =
            ModelManager_saveTransmitterSettings(working);
        const bool accentSaved =
            ModelManager_saveUiAccentColor(workingAccent);
        if (!settingsSaved || !accentSaved) {
            UiManager_showRuntimeToast("SAVE FAILED", "THEME REMAINS UNSAVED");
            return;
        }
        BatterySafety_configure(working);
        dirty = false;
    }
    navigate(SCREEN_SETTINGS_TRANSMITTER);
}

void activateThemeRow(int row) {
    selected = constrain(row, 0, 1);
    if (selected == 0) {
        working.themeMode = working.themeMode == UI_THEME_LIGHT
            ? UI_THEME_DARK
            : UI_THEME_LIGHT;
    } else {
        workingAccent = (UiAccentColor)(
            ((int)workingAccent + 1) % UI_ACCENT_COUNT);
    }
    preview();
    redraw();
}

}  // namespace

void SystemSettingsEditor_begin(
    SystemSettingsEditor_NavigateFn navigateCallback,
    SystemSettingsEditor_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

bool SystemSettingsEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_TX_THEME_SETTINGS;
}

bool SystemSettingsEditor_openFromList(int itemIndex) {
    if (itemIndex == TX_MENU_THEME) {
        lastListIndex = itemIndex;
        selected = 0;
        loadWorking();
        navigate(SCREEN_TX_THEME_SETTINGS);
        return true;
    }
    return false;
}

int SystemSettingsEditor_lastListIndex() { return lastListIndex; }

void SystemSettingsEditor_render(UiScreen screen) {
    if (screen == SCREEN_TX_THEME_SETTINGS) {
        UiManager_showThemeSettings(
            working.themeMode,
            workingAccent,
            selected
        );
    }
}

void SystemSettingsEditor_handleBack(UiScreen screen) {
    if (screen == SCREEN_TX_THEME_SETTINGS) saveTheme();
}

void SystemSettingsEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (screen != SCREEN_TX_THEME_SETTINGS) return;
    if (left) {
        saveTheme();
        return;
    }
    if (up || down) {
        selected = selected == 0 ? 1 : 0;
        redraw();
    } else if (mid || right) activateThemeRow(selected);
}

void SystemSettingsEditor_handleTouch(UiScreen screen, int itemOrAction) {
    if (screen != SCREEN_TX_THEME_SETTINGS) return;
    if (itemOrAction >= UI_THEME_ACTION_MODE_BASE &&
        itemOrAction < UI_THEME_ACTION_MODE_BASE + 2) {
        working.themeMode = itemOrAction == UI_THEME_ACTION_MODE_BASE
            ? UI_THEME_DARK
            : UI_THEME_LIGHT;
        preview();
    } else if (itemOrAction >= UI_THEME_ACTION_ACCENT_BASE &&
        itemOrAction < UI_THEME_ACTION_ACCENT_BASE + UI_ACCENT_COUNT) {
        workingAccent = (UiAccentColor)(
            itemOrAction - UI_THEME_ACTION_ACCENT_BASE);
        preview();
    }
}

void SystemSettingsEditor_handleFocus(UiScreen screen, int itemIndex) {
    if (screen == SCREEN_TX_THEME_SETTINGS &&
        itemIndex >= 0 && itemIndex < 2) selected = itemIndex;
}
