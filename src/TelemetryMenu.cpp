#include "TelemetryMenu.h"

#include <stdio.h>

#include "SharedState.h"
#include "TelemetrySessionLogger.h"
#include "UiGlobalActions.h"
#include "UiManager.h"

namespace {

constexpr int PAGE_COUNT = 5;
const char *PAGE_NAMES[PAGE_COUNT] = {
    "Link Quality",
    "Receiver Power",
    "GPS / Speed",
    "Orientation",
    "Session Log"
};

TelemetryMenu_NavigateFn navigateFn = nullptr;
TelemetryMenu_RedrawFn redrawFn = nullptr;
int selected = 0;
int openPage = 0;
bool resetArmed = false;

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

void wrapSelected() {
    if (selected < 0) selected = PAGE_COUNT - 1;
    else if (selected >= PAGE_COUNT) selected = 0;
}

void showLink(const TelemetryState &telemetry) {
    char text[420];
    snprintf(
        text, sizeof(text),
        "#F29CA3 LINK QUALITY#\n"
        "#F4F7FB STATUS  %s#\n"
        "#F4F7FB RSSI  %d / %d dBm#\n"
        "#F4F7FB LQ  %u%%   SNR  %d dB#\n"
        "#F4F7FB DOWNLINK  %d dBm / %u%%#\n"
        "#718099 MINIMUM  %d dBm / %u%%#",
        telemetry.online ? "ONLINE" : "OFFLINE",
        telemetry.rssi,
        telemetry.rssi2,
        telemetry.lq,
        telemetry.snr,
        telemetry.downlinkRssi,
        telemetry.downlinkLq,
        telemetry.minimumRssi,
        telemetry.minimumLq
    );
    UiManager_showPage("LINK QUALITY", text);
}

void showPower(const TelemetryState &telemetry) {
    char text[420];
    const bool seen = telemetry.receiverBatteryUpdateMs != 0;
    snprintf(
        text, sizeof(text),
        "#F29CA3 RECEIVER POWER#\n"
        "#F4F7FB SENSOR  %s#\n"
        "#F4F7FB VOLTAGE  %.2f V#\n"
        "#F4F7FB CURRENT  %.2f A#\n"
        "#F4F7FB USED  %lu mAh#\n"
        "#718099 REMAINING  %u%%#",
        seen ? "DISCOVERED" : "WAITING",
        telemetry.receiverVoltageMv / 1000.0f,
        telemetry.receiverCurrentMa / 1000.0f,
        (unsigned long)telemetry.receiverCapacityMah,
        telemetry.receiverRemainingPercent
    );
    UiManager_showPage("RECEIVER POWER", text);
}

void showGps(const TelemetryState &telemetry) {
    char text[480];
    snprintf(
        text, sizeof(text),
        "#F29CA3 GPS / SPEED#\n"
        "#F4F7FB SENSOR  %s   SATS  %u#\n"
        "#F4F7FB SPEED  %.1f km/h#\n"
        "#F4F7FB HEADING  %.1f deg#\n"
        "#F4F7FB ALTITUDE  %d m#\n"
        "#718099 %.6f, %.6f#",
        telemetry.gpsSeen ? "DISCOVERED" : "WAITING",
        telemetry.satellites,
        telemetry.groundSpeedDeciKph / 10.0f,
        telemetry.headingCentiDeg / 100.0f,
        telemetry.altitudeM,
        telemetry.latitudeDegE7 / 10000000.0,
        telemetry.longitudeDegE7 / 10000000.0
    );
    UiManager_showPage("GPS / SPEED", text);
}

void showOrientation(const TelemetryState &telemetry) {
    char text[430];
    const float radiansToDegrees = 57.2957795f / 10000.0f;
    snprintf(
        text, sizeof(text),
        "#F29CA3 ORIENTATION#\n"
        "#F4F7FB ATTITUDE  %s#\n"
        "#F4F7FB PITCH  %.1f deg#\n"
        "#F4F7FB ROLL  %.1f deg#\n"
        "#F4F7FB YAW  %.1f deg#\n"
        "#F4F7FB VARIO  %.2f m/s#\n"
        "#718099 MODE  %s#",
        telemetry.attitudeSeen ? "DISCOVERED" : "WAITING",
        telemetry.pitchRadX10000 * radiansToDegrees,
        telemetry.rollRadX10000 * radiansToDegrees,
        telemetry.yawRadX10000 * radiansToDegrees,
        telemetry.verticalSpeedCms / 100.0f,
        telemetry.flightModeSeen ? telemetry.flightMode : "--"
    );
    UiManager_showPage("ORIENTATION", text);
}

void showSession() {
    const TelemetrySessionSnapshot session = TelemetrySessionLogger_snapshot();
    static char labels[6][42];
    static const char *items[6];
    snprintf(labels[0], sizeof(labels[0]), "DURATION  %lu:%02lu",
        (unsigned long)(session.durationSeconds / 60U),
        (unsigned long)(session.durationSeconds % 60U));
    snprintf(labels[1], sizeof(labels[1]), "SAMPLES  %u / %u",
        session.sampleCount, session.capacity);
    snprintf(labels[2], sizeof(labels[2]), "MIN LINK  %d dBm / %u%%",
        session.minimumRssi, session.minimumLinkQuality);
    snprintf(labels[3], sizeof(labels[3]), "MAX SPEED  %.1f km/h",
        session.maximumSpeedDeciKph / 10.0f);
    snprintf(labels[4], sizeof(labels[4]), "DISTANCE  %lu m",
        (unsigned long)session.distanceM);
    snprintf(labels[5], sizeof(labels[5]), "%s",
        resetArmed ? "TAP AGAIN TO RESET" : "RESET SESSION LOG");
    for (int row = 0; row < 6; row++) items[row] = labels[row];
    UiManager_showMenuList(
        "SESSION TELEMETRY",
        session.active ? "RECORDING / 1 Hz" : "WAITING FOR LINK",
        items,
        6,
        5,
        "BOUNDED PSRAM LOG / OLDEST SAMPLE ROLLS OFF"
    );
}

void openSelected() {
    openPage = selected;
    resetArmed = false;
    navigate(openPage == 4 ? SCREEN_TELEMETRY_LOG : SCREEN_TELEMETRY_PAGE);
}

}  // namespace

void TelemetryMenu_begin(
    TelemetryMenu_NavigateFn navigateCallback,
    TelemetryMenu_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

void TelemetryMenu_open() {
    selected = 0;
    resetArmed = false;
    navigate(SCREEN_TELEMETRY);
}

bool TelemetryMenu_ownsScreen(UiScreen screen) {
    return screen == SCREEN_TELEMETRY ||
        screen == SCREEN_TELEMETRY_PAGE ||
        screen == SCREEN_TELEMETRY_LOG;
}

void TelemetryMenu_render(UiScreen screen) {
    if (screen == SCREEN_TELEMETRY) {
        UiManager_showMenuList(
            "TELEMETRY",
            "AUTO-DISCOVERED CRSF SENSORS",
            PAGE_NAMES,
            PAGE_COUNT,
            selected,
            "OPEN A LIVE PAGE"
        );
    } else if (screen == SCREEN_TELEMETRY_LOG) {
        showSession();
    } else {
        TelemetryState telemetry;
        SharedState_getTelemetry(telemetry, 0);
        if (openPage == 0) showLink(telemetry);
        else if (openPage == 1) showPower(telemetry);
        else if (openPage == 2) showGps(telemetry);
        else showOrientation(telemetry);
    }
}

void TelemetryMenu_handleBack(UiScreen screen) {
    resetArmed = false;
    if (screen == SCREEN_TELEMETRY) navigate(SCREEN_SETTINGS_RECEIVER);
    else navigate(SCREEN_TELEMETRY);
}

void TelemetryMenu_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (left) {
        TelemetryMenu_handleBack(screen);
        return;
    }
    if (screen == SCREEN_TELEMETRY) {
        if (up) selected--;
        else if (down) selected++;
        else if (mid || right) {
            openSelected();
            return;
        } else return;
        wrapSelected();
        redraw();
    } else if (screen == SCREEN_TELEMETRY_PAGE && (up || down || right)) {
        openPage += down || right ? 1 : -1;
        if (openPage < 0) openPage = 3;
        if (openPage > 3) openPage = 0;
        redraw();
    } else if (screen == SCREEN_TELEMETRY_LOG && mid) {
        if (resetArmed) {
            TelemetrySessionLogger_reset();
            resetArmed = false;
        } else resetArmed = true;
        redraw();
    }
}

void TelemetryMenu_handleTouch(UiScreen screen, int itemOrAction) {
    if (itemOrAction == UI_GLOBAL_ACTION_SAVE) {
        TelemetryMenu_handleBack(screen);
        return;
    }
    if (screen == SCREEN_TELEMETRY && itemOrAction >= 0 && itemOrAction < PAGE_COUNT) {
        selected = itemOrAction;
        openSelected();
    } else if (screen == SCREEN_TELEMETRY_LOG && itemOrAction == 5) {
        if (resetArmed) {
            TelemetrySessionLogger_reset();
            resetArmed = false;
        } else resetArmed = true;
        redraw();
    }
}

void TelemetryMenu_handleFocus(UiScreen screen, int itemIndex) {
    if (screen == SCREEN_TELEMETRY && itemIndex >= 0 && itemIndex < PAGE_COUNT) {
        selected = itemIndex;
    }
}
