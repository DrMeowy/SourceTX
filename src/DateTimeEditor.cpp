#include "DateTimeEditor.h"

#include <stdio.h>

#include "DashboardClock.h"
#include "UiGlobalActions.h"
#include "UiManager.h"
#include "UiValueEditorView.h"

namespace {

constexpr int FIELD_COUNT = 5;
const UiValueEditorActions VALUE_ACTIONS = {"-", "", "+"};
DateTimeEditor_NavigateFn navigateFn = nullptr;
DateTimeEditor_RedrawFn redrawFn = nullptr;
DashboardClockSettings working;
int selected = 0;
int editingField = 0;
UiScreen returnScreen = SCREEN_SETTINGS_TRANSMITTER;
bool dirty = false;

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

void openEditor(UiScreen destinationAfterEdit) {
    working = DashboardClock_settings();
    selected = 0;
    returnScreen = destinationAfterEdit;
    dirty = false;
    navigate(SCREEN_TX_DATE_TIME_SETTINGS);
}

bool leapYear(uint16_t year) {
    return year % 400 == 0 || (year % 4 == 0 && year % 100 != 0);
}

uint8_t daysInMonth(uint16_t year, uint8_t month) {
    static const uint8_t DAYS[] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };
    return month == 2 && leapYear(year) ? 29 : DAYS[month - 1];
}

void clampDay() {
    const uint8_t maximum = daysInMonth(working.year, working.month);
    if (working.day > maximum) working.day = maximum;
}

void adjust(int direction) {
    if (editingField == 0) {
        working.year = (uint16_t)constrain(
            (int)working.year + direction, 2024, 2099
        );
        clampDay();
    } else if (editingField == 1) {
        int value = working.month + direction;
        if (value < 1) value = 12;
        if (value > 12) value = 1;
        working.month = value;
        clampDay();
    } else if (editingField == 2) {
        const int maximum = daysInMonth(working.year, working.month);
        int value = working.day + direction;
        if (value < 1) value = maximum;
        if (value > maximum) value = 1;
        working.day = value;
    } else if (editingField == 3) {
        int value = working.hour + direction;
        if (value < 0) value = 23;
        if (value > 23) value = 0;
        working.hour = value;
    } else {
        int value = working.minute + direction;
        if (value < 0) value = 59;
        if (value > 59) value = 0;
        working.minute = value;
    }
    dirty = true;
    redraw();
}

void openValue(int field) {
    if (field < 0 || field >= FIELD_COUNT) return;
    editingField = field;
    selected = field;
    navigate(SCREEN_TX_DATE_TIME_VALUE_EDIT);
}

void showList() {
    static char labels[FIELD_COUNT][28];
    static const char *items[FIELD_COUNT];
    snprintf(labels[0], sizeof(labels[0]), "YEAR  %u", working.year);
    snprintf(labels[1], sizeof(labels[1]), "MONTH  %02u", working.month);
    snprintf(labels[2], sizeof(labels[2]), "DAY  %02u", working.day);
    snprintf(labels[3], sizeof(labels[3]), "HOUR  %02u", working.hour);
    snprintf(labels[4], sizeof(labels[4]), "MINUTE  %02u", working.minute);
    for (int index = 0; index < FIELD_COUNT; index++) items[index] = labels[index];
    UiManager_showMenuList(
        "DATE & TIME",
        "24-HOUR SETUP / 12-HOUR DASHBOARD",
        items,
        FIELD_COUNT,
        selected,
        "SET MANUALLY / RTC READY"
    );
}

void showValue() {
    static const char *const NAMES[] = {
        "YEAR", "MONTH", "DAY", "HOUR (24H)", "MINUTE"
    };
    const unsigned values[] = {
        working.year, working.month, working.day, working.hour, working.minute
    };
    char value[16];
    snprintf(value, sizeof(value), "%02u", values[editingField]);
    const UiValueEditorField field = {
        NAMES[editingField], value, 0, false
    };
    UiManager_showValueEditor(
        "DATE & TIME", "RADIO CLOCK", &field, 1, 0, VALUE_ACTIONS
    );
}

}  // namespace

void DateTimeEditor_begin(
    DateTimeEditor_NavigateFn navigateCallback,
    DateTimeEditor_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

bool DateTimeEditor_openFromTransmitterList(int itemIndex) {
    if (itemIndex != 12) return false;
    openEditor(SCREEN_SETTINGS_TRANSMITTER);
    return true;
}

void DateTimeEditor_openQuick() {
    openEditor(SCREEN_DASHBOARD);
}

bool DateTimeEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_TX_DATE_TIME_SETTINGS ||
        screen == SCREEN_TX_DATE_TIME_VALUE_EDIT;
}

void DateTimeEditor_render(UiScreen screen) {
    if (screen == SCREEN_TX_DATE_TIME_SETTINGS) showList();
    else if (screen == SCREEN_TX_DATE_TIME_VALUE_EDIT) showValue();
}

void DateTimeEditor_handleBack(UiScreen screen) {
    if (screen == SCREEN_TX_DATE_TIME_VALUE_EDIT) {
        navigate(SCREEN_TX_DATE_TIME_SETTINGS);
    } else {
        if (dirty) DashboardClock_set(working);
        navigate(returnScreen);
    }
}

void DateTimeEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (left) {
        DateTimeEditor_handleBack(screen);
        return;
    }
    if (screen == SCREEN_TX_DATE_TIME_VALUE_EDIT) {
        if (up || right) adjust(1);
        else if (down) adjust(-1);
        else if (mid) navigate(SCREEN_TX_DATE_TIME_SETTINGS);
        return;
    }
    if (up) selected = selected <= 0 ? FIELD_COUNT - 1 : selected - 1;
    else if (down) selected = selected >= FIELD_COUNT - 1 ? 0 : selected + 1;
    if (up || down) redraw();
    else if (mid || right) openValue(selected);
}

void DateTimeEditor_handleTouch(UiScreen screen, int itemOrAction) {
    if (itemOrAction == UI_GLOBAL_ACTION_SAVE) {
        if (screen == SCREEN_TX_DATE_TIME_SETTINGS) {
            if (dirty) DashboardClock_set(working);
            navigate(returnScreen);
        }
        return;
    }
    if (screen == SCREEN_TX_DATE_TIME_VALUE_EDIT) {
        if (itemOrAction == UI_VALUE_ACTION_DECREMENT) adjust(-1);
        else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) adjust(1);
        else if (itemOrAction == UI_VALUE_ACTION_SAVE) {
            navigate(SCREEN_TX_DATE_TIME_SETTINGS);
        }
        return;
    }
    if (itemOrAction >= 0 && itemOrAction < FIELD_COUNT) {
        openValue(itemOrAction);
    }
}

void DateTimeEditor_handleFocus(UiScreen screen, int itemIndex) {
    if (
        screen == SCREEN_TX_DATE_TIME_SETTINGS &&
        itemIndex >= 0 && itemIndex < FIELD_COUNT
    ) selected = itemIndex;
}
