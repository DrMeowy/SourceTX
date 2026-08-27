#include "TelemetryHistoryMenu.h"

#include <stdio.h>

#include "TelemetryRunHistory.h"
#include "TelemetryUnits.h"
#include "UiGlobalActions.h"
#include "UiManager.h"

namespace {

enum HistoryDialog : uint8_t {
    HISTORY_DIALOG_NONE = 0,
    HISTORY_DIALOG_DETAIL,
    HISTORY_DIALOG_CLEAR
};

TelemetryHistoryMenu_NavigateFn navigateFn = nullptr;
TelemetryHistoryMenu_RedrawFn redrawFn = nullptr;
UiScreen returnScreen = SCREEN_TELEMETRY_LOG;
HistoryDialog dialog = HISTORY_DIALOG_NONE;
int selectedRow = 0;

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

void dismissDialog() {
    dialog = HISTORY_DIALOG_NONE;
    UiManager_hideConfirmation();
}

void showRecord(uint8_t index) {
    TelemetryRunRecord record;
    if (!TelemetryRunHistory_get(index, record)) return;
    char title[32];
    char message[192];
    snprintf(
        title,
        sizeof(title),
        "RUN %u  %02u/%02u %02u:%02u",
        index + 1,
        record.dateTime.month,
        record.dateTime.day,
        record.dateTime.hour,
        record.dateTime.minute
    );
    char zero50[20];
    char zero100[20];
    char distance[24];
    TelemetryUnits::formatDistance(
        record.distanceM, distance, sizeof(distance));
    if (record.zeroTo50Ms > 0) {
        snprintf(zero50, sizeof(zero50), "%.2f sec",
            record.zeroTo50Ms / 1000.0f);
    } else snprintf(zero50, sizeof(zero50), "--");
    if (record.zeroTo100Ms > 0) {
        snprintf(zero100, sizeof(zero100), "%.2f sec",
            record.zeroTo100Ms / 1000.0f);
    } else snprintf(zero100, sizeof(zero100), "--");
    snprintf(
        message,
        sizeof(message),
        "MAX  %.1f %s     DIST  %s\n"
        "TIME  %lu:%02lu     MIN LQ  %u%% / %d dBm\n"
        "%s   %s\n"
        "%s  %s",
        TelemetryUnits::speed(record.maximumSpeedDeciKph),
        TelemetryUnits::speedUnit(),
        distance,
        (unsigned long)(record.durationSeconds / 60U),
        (unsigned long)(record.durationSeconds % 60U),
        record.minimumLinkQuality,
        record.minimumRssi,
        TelemetryUnits::imperial() ? "0-31 mph" : "0-50 km/h",
        zero50,
        TelemetryUnits::imperial() ? "0-62 mph" : "0-100 km/h",
        zero100
    );
    dialog = HISTORY_DIALOG_DETAIL;
    UiManager_showConfirmation(title, message, "OK", false, false);
}

void requestClear() {
    dialog = HISTORY_DIALOG_CLEAR;
    UiManager_showConfirmation(
        "CLEAR RUN HISTORY",
        "ERASE ALL SAVED TELEMETRY RUN SUMMARIES?",
        "CLEAR",
        true,
        true
    );
}

void confirmClear() {
    if (!TelemetryRunHistory_clear()) {
        dialog = HISTORY_DIALOG_DETAIL;
        UiManager_showConfirmation(
            "HISTORY NOT CLEARED",
            "STORAGE WRITE FAILED. SAVED RUNS WERE RETAINED.",
            "OK",
            false,
            true
        );
        return;
    }
    selectedRow = 0;
    dismissDialog();
    redraw();
}

void activateRow(int row) {
    const int count = TelemetryRunHistory_count();
    if (count == 0) return;
    selectedRow = constrain(row, 0, count);
    if (selectedRow == count) requestClear();
    else showRecord((uint8_t)selectedRow);
}

}  // namespace

void TelemetryHistoryMenu_begin(
    TelemetryHistoryMenu_NavigateFn navigateCallback,
    TelemetryHistoryMenu_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

void TelemetryHistoryMenu_open(UiScreen returnDestination) {
    returnScreen = returnDestination;
    selectedRow = 0;
    dialog = HISTORY_DIALOG_NONE;
    navigate(SCREEN_TELEMETRY_HISTORY);
}

bool TelemetryHistoryMenu_ownsScreen(UiScreen screen) {
    return screen == SCREEN_TELEMETRY_HISTORY;
}

void TelemetryHistoryMenu_render() {
    const int count = TelemetryRunHistory_count();
    static char labels[TELEMETRY_RUN_HISTORY_CAPACITY + 1][64];
    static const char *items[TELEMETRY_RUN_HISTORY_CAPACITY + 1];
    int itemCount = 0;
    for (int index = 0; index < count; index++) {
        TelemetryRunRecord record;
        if (!TelemetryRunHistory_get((uint8_t)index, record)) continue;
        char distance[24];
        TelemetryUnits::formatDistance(
            record.distanceM, distance, sizeof(distance));
        snprintf(
            labels[itemCount],
            sizeof(labels[itemCount]),
            "RUN %d  %02u/%02u %02u:%02u   %.1f %s   %s",
            index + 1,
            record.dateTime.month,
            record.dateTime.day,
            record.dateTime.hour,
            record.dateTime.minute,
            TelemetryUnits::speed(record.maximumSpeedDeciKph),
            TelemetryUnits::speedUnit(),
            distance
        );
        items[itemCount] = labels[itemCount];
        itemCount++;
    }
    if (count == 0) {
        snprintf(labels[0], sizeof(labels[0]), "NO SAVED RUNS");
        items[0] = labels[0];
        itemCount = 1;
        selectedRow = 0;
    } else {
        snprintf(labels[itemCount], sizeof(labels[itemCount]), "CLEAR HISTORY");
        items[itemCount] = labels[itemCount];
        itemCount++;
        selectedRow = constrain(selectedRow, 0, itemCount - 1);
    }
    UiManager_showMenuList(
        "RUN HISTORY",
        "NEWEST FIRST / LAST 8 RUNS",
        items,
        itemCount,
        selectedRow,
        "RUNS ARE SAVED ONLY WHEN A SESSION IS RESET"
    );
}

void TelemetryHistoryMenu_handleBack() {
    if (dialog != HISTORY_DIALOG_NONE) {
        dismissDialog();
        return;
    }
    navigate(returnScreen);
}

void TelemetryHistoryMenu_handleInput(
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    (void)right;
    if (dialog != HISTORY_DIALOG_NONE) {
        if (left) dismissDialog();
        else if (mid) {
            if (dialog == HISTORY_DIALOG_CLEAR) confirmClear();
            else dismissDialog();
        }
        return;
    }
    if (left) {
        TelemetryHistoryMenu_handleBack();
        return;
    }
    const int count = TelemetryRunHistory_count();
    const int rows = count == 0 ? 1 : count + 1;
    if (up) selectedRow = selectedRow <= 0 ? rows - 1 : selectedRow - 1;
    else if (down) selectedRow = selectedRow >= rows - 1 ? 0 : selectedRow + 1;
    if (up || down) redraw();
    else if (mid) activateRow(selectedRow);
}

void TelemetryHistoryMenu_handleTouch(int itemOrAction) {
    if (dialog != HISTORY_DIALOG_NONE) {
        if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CONFIRM) {
            if (dialog == HISTORY_DIALOG_CLEAR) confirmClear();
            else dismissDialog();
        } else if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CANCEL) {
            dismissDialog();
        }
        return;
    }
    if (itemOrAction == UI_GLOBAL_ACTION_SAVE) {
        TelemetryHistoryMenu_handleBack();
    } else if (itemOrAction >= 0) activateRow(itemOrAction);
}

void TelemetryHistoryMenu_handleFocus(int itemIndex) {
    const int count = TelemetryRunHistory_count();
    const int rows = count == 0 ? 1 : count + 1;
    if (itemIndex >= 0 && itemIndex < rows) selectedRow = itemIndex;
}
