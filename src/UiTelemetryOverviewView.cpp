#include "UiTelemetryOverviewView.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "DisplayConfig.h"
#include "RxBatteryCalibration.h"
#include "TelemetryUnits.h"
#include "SharedState.h"
#include "TelemetrySessionLogger.h"
#include "UiTheme.h"

namespace {

constexpr int CARD_CAPACITY = 6;
constexpr int MARGIN = 8;
constexpr int GAP = 6;
constexpr int BUTTON_HEIGHT = 38;
int viewHeight() { return DisplayConfig_height() - UI_CONTENT_Y; }
int halfCardWidth() {
    return (DisplayConfig_width() - MARGIN * 2 - GAP) / 2;
}
int fullCardWidth() { return DisplayConfig_width() - MARGIN * 2; }
int cardRegionHeight() {
    return viewHeight() - MARGIN * 2 - BUTTON_HEIGHT - GAP;
}
int standardCardHeight() { return (cardRegionHeight() - GAP) / 2; }
int compactCardHeight() { return (cardRegionHeight() - GAP * 2) / 3; }

lv_obj_t *container = nullptr;
lv_obj_t *cards[CARD_CAPACITY] = {nullptr};
lv_obj_t *titles[CARD_CAPACITY] = {nullptr};
lv_obj_t *values[CARD_CAPACITY] = {nullptr};
int cardActions[CARD_CAPACITY] = {-1, -1, -1, -1, -1, -1};
lv_obj_t *emptyLabel = nullptr;
constexpr int ACTION_CAPACITY = 3;
lv_obj_t *actionButtons[ACTION_CAPACITY] = {nullptr, nullptr, nullptr};
lv_obj_t *actionLabels[ACTION_CAPACITY] = {nullptr, nullptr, nullptr};
UiTelemetryOverviewView_ActivateFn activateCallback = nullptr;
int pressedAction = -1;
int pressedCard = -1;
int lastLayoutCount = -1;
int actions[ACTION_CAPACITY] = {
    UI_TELEMETRY_ACTION_SESSION_LOG, -1, -1
};
bool showingSession = false;
bool showingSpeedRun = false;
bool showingLapTimer = false;

bool releaseInside(lv_event_t *event, lv_obj_t *target) {
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr || target == nullptr) return false;
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(target, &area);
    return point.x >= area.x1 && point.x <= area.x2 &&
        point.y >= area.y1 && point.y <= area.y2;
}

void handleCardInput(lv_event_t *event) {
    const int index = (int)(intptr_t)lv_event_get_user_data(event);
    if (index < 0 || index >= CARD_CAPACITY) return;
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        if (cardActions[index] < 0) return;
        pressedCard = index;
        UiTheme::styleCard(cards[index], true);
    } else if (code == LV_EVENT_PRESS_LOST) {
        if (pressedCard == index) pressedCard = -1;
        UiTheme::styleCard(cards[index], false);
    } else if (code == LV_EVENT_RELEASED) {
        const bool activate =
            pressedCard == index &&
            cardActions[index] >= 0 &&
            releaseInside(event, cards[index]);
        pressedCard = -1;
        UiTheme::styleCard(cards[index], false);
        if (activate && activateCallback != nullptr) {
            activateCallback(cardActions[index]);
        }
    }
}

void handleSessionInput(lv_event_t *event) {
    const int index = (int)(intptr_t)lv_event_get_user_data(event);
    if (index < 0 || index >= ACTION_CAPACITY ||
        actionButtons[index] == nullptr) return;
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        pressedAction = index;
        UiTheme::styleButton(actionButtons[index], true, true);
    } else if (code == LV_EVENT_PRESS_LOST) {
        if (pressedAction == index) pressedAction = -1;
        UiTheme::styleButton(actionButtons[index], false, true);
    } else if (code == LV_EVENT_RELEASED) {
        const bool activate = pressedAction == index && actions[index] >= 0 &&
            releaseInside(event, actionButtons[index]);
        pressedAction = -1;
        UiTheme::styleButton(actionButtons[index], false, true);
        if (activate && activateCallback != nullptr) {
            activateCallback(actions[index]);
        }
    }
}

void setLabelText(lv_obj_t *label, const char *text) {
    if (label == nullptr) return;
    const char *next = text != nullptr ? text : "";
    const char *current = lv_label_get_text(label);
    if (current == nullptr || strcmp(current, next) != 0) {
        lv_label_set_text(label, next);
    }
}

void formatLapTime(uint32_t elapsedMs, char *out, size_t outSize) {
    if (out == nullptr || outSize == 0) return;
    if (elapsedMs == 0) {
        snprintf(out, outSize, "--:--.---");
        return;
    }
    const uint32_t minutes = elapsedMs / 60000U;
    const uint32_t seconds = (elapsedMs / 1000U) % 60U;
    const uint32_t milliseconds = elapsedMs % 1000U;
    snprintf(
        out,
        outSize,
        "%02lu:%02lu.%03lu",
        (unsigned long)minutes,
        (unsigned long)seconds,
        (unsigned long)milliseconds
    );
}

void layoutCards(int count) {
    if (count == lastLayoutCount) return;
    lastLayoutCount = count;
    const int rows = (count + 1) / 2;
    const int cardHeight = rows >= 3
        ? compactCardHeight()
        : standardCardHeight();

    for (int index = 0; index < count; index++) {
        const bool fullWidth =
            (count == 1) || ((count & 1) != 0 && index == count - 1);
        const int row = index / 2;
        const int column = index % 2;
        const int width = fullWidth ? fullCardWidth() : halfCardWidth();
        const int x = fullWidth
            ? MARGIN
            : MARGIN + column * (halfCardWidth() + GAP);
        const int y = MARGIN + row * (cardHeight + GAP);
        lv_obj_set_pos(cards[index], x, y);
        lv_obj_set_size(cards[index], width, cardHeight);
        lv_obj_set_width(values[index], width - 24);
    }
}

void addCard(
    int &count,
    const char *title,
    const char *value,
    int cardAction = -1
) {
    if (count >= CARD_CAPACITY) return;
    setLabelText(titles[count], title);
    setLabelText(values[count], value);
    cardActions[count] = cardAction;
    UiTheme::setVisible(cards[count], true);
    count++;
}

void finishCards(
    int cardCount,
    const char *actionText,
    int actionValue,
    bool sessionMode,
    bool speedRunMode = false,
    const char *secondaryActionText = nullptr,
    int secondaryActionValue = -1,
    const char *tertiaryActionText = nullptr,
    int tertiaryActionValue = -1,
    bool lapTimerMode = false
) {
    for (int index = cardCount; index < CARD_CAPACITY; index++) {
        cardActions[index] = -1;
        UiTheme::setVisible(cards[index], false);
    }
    layoutCards(cardCount);
    UiTheme::setVisible(emptyLabel, cardCount == 0);
    const char *texts[ACTION_CAPACITY] = {
        actionText, secondaryActionText, tertiaryActionText
    };
    const int values[ACTION_CAPACITY] = {
        actionValue, secondaryActionValue, tertiaryActionValue
    };
    int actionCount = 1;
    if (secondaryActionText != nullptr && secondaryActionValue >= 0) {
        actionCount = 2;
    }
    if (tertiaryActionText != nullptr && tertiaryActionValue >= 0) {
        actionCount = 3;
    }
    const int buttonWidth =
        (fullCardWidth() - GAP * (actionCount - 1)) / actionCount;
    for (int index = 0; index < ACTION_CAPACITY; index++) {
        const bool visible = index < actionCount;
        actions[index] = visible ? values[index] : -1;
        if (visible) {
            lv_obj_set_pos(
                actionButtons[index],
                MARGIN + index * (buttonWidth + GAP),
                viewHeight() - MARGIN - BUTTON_HEIGHT
            );
            lv_obj_set_size(actionButtons[index], buttonWidth, BUTTON_HEIGHT);
            setLabelText(actionLabels[index], texts[index]);
            lv_obj_center(actionLabels[index]);
        }
        UiTheme::setVisible(actionButtons[index], visible);
    }
    showingSession = sessionMode;
    showingSpeedRun = speedRunMode;
    showingLapTimer = lapTimerMode;
    if (pressedAction < 0) {
        for (int index = 0; index < ACTION_CAPACITY; index++) {
            UiTheme::styleButton(actionButtons[index], false, true);
        }
    }
    UiTheme::setVisible(container, true);
}

}  // namespace

void UiTelemetryOverviewView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;
    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DisplayConfig_width(), viewHeight());

    for (int index = 0; index < CARD_CAPACITY; index++) {
        cards[index] = UiTheme::createPanel(container, UiTheme::surface());
        lv_obj_set_pos(cards[index], MARGIN, MARGIN);
        lv_obj_set_size(cards[index], halfCardWidth(), standardCardHeight());
        UiTheme::styleCard(cards[index], false);
        lv_obj_add_flag(cards[index], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            cards[index],
            handleCardInput,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)index)
        );

        titles[index] = lv_label_create(cards[index]);
        lv_obj_set_style_text_font(titles[index], UiTheme::titleFont(), 0);
        lv_obj_set_style_text_color(titles[index], UiTheme::accent(), 0);
        lv_label_set_text(titles[index], "");
        lv_obj_set_pos(titles[index], 12, 9);

        values[index] = lv_label_create(cards[index]);
        lv_obj_set_width(values[index], halfCardWidth() - 24);
        lv_obj_set_style_text_font(values[index], UiTheme::bodyFont(), 0);
        lv_obj_set_style_text_color(values[index], UiTheme::text(), 0);
        lv_obj_set_style_text_line_space(values[index], 3, 0);
        lv_obj_set_pos(values[index], 12, 32);
        lv_label_set_long_mode(values[index], LV_LABEL_LONG_WRAP);
        lv_label_set_text(values[index], "");
        UiTheme::setVisible(cards[index], false);
    }

    emptyLabel = lv_label_create(container);
    lv_obj_set_width(emptyLabel, DisplayConfig_width() - MARGIN * 4);
    lv_obj_set_style_text_font(emptyLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(emptyLabel, UiTheme::muted(), 0);
    lv_obj_set_style_text_align(emptyLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(emptyLabel, 7, 0);
    lv_label_set_text(
        emptyLabel,
        "WAITING FOR TELEMETRY\nCONNECT A RECEIVER TO DISCOVER SENSORS"
    );
    lv_obj_align(emptyLabel, LV_ALIGN_TOP_MID, 0, MARGIN + 56);

    for (int index = 0; index < ACTION_CAPACITY; index++) {
        actionButtons[index] = UiTheme::createPanel(
            container, UiTheme::button());
        lv_obj_set_pos(
            actionButtons[index],
            MARGIN,
            viewHeight() - MARGIN - BUTTON_HEIGHT
        );
        lv_obj_set_size(actionButtons[index], fullCardWidth(), BUTTON_HEIGHT);
        UiTheme::styleButton(actionButtons[index], false, true);
        lv_obj_add_flag(actionButtons[index], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            actionButtons[index],
            handleSessionInput,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)index)
        );
        actionLabels[index] = lv_label_create(actionButtons[index]);
        lv_obj_set_style_text_font(
            actionLabels[index], UiTheme::titleFont(), 0);
        lv_obj_set_style_text_color(
            actionLabels[index], UiTheme::text(), 0);
        lv_label_set_text(actionLabels[index], "");
        lv_obj_center(actionLabels[index]);
    }
    UiTelemetryOverviewView_hide();
}

void UiTelemetryOverviewView_setActivateCallback(
    UiTelemetryOverviewView_ActivateFn callback
) {
    activateCallback = callback;
}

void UiTelemetryOverviewView_show(const TelemetryState &telemetry) {
    if (container == nullptr) return;
    char text[160];
    int cardCount = 0;

    if (telemetry.online) {
        snprintf(text, sizeof(text),
            "RSSI  %d / %d dBm\nLQ  %u%%   SNR  %+d dB",
            telemetry.rssi, telemetry.rssi2, telemetry.lq, telemetry.snr);
        addCard(
            cardCount,
            "LINK QUALITY",
            text,
            UI_TELEMETRY_ACTION_LINK_SETTINGS
        );
    }

    ModelConfig model;
    uint8_t modelIndex = 1;
    if (telemetry.online && telemetry.receiverBatteryValid &&
        SharedState_getActiveModel(model, modelIndex, 0)) {
        const uint32_t correctedMv =
            RxBatteryCalibration::correctedMillivolts(
                telemetry.receiverVoltageMv, model.rxBattery);
        if (model.rxBattery.cellCount == RX_BATTERY_CELLS_AUTO) {
            snprintf(text, sizeof(text),
                "%.2f V   SELECT CELLS   %.2f A\nUSED  %lu mAh",
                correctedMv / 1000.0f,
                telemetry.receiverCurrentMa / 1000.0f,
                (unsigned long)telemetry.receiverCapacityMah);
        } else {
            const uint8_t percent = RxBatteryCalibration::estimatedPercent(
                correctedMv, model.rxBattery);
            snprintf(text, sizeof(text),
                "%.2f V   %u%%   %.2f A\nUSED  %lu mAh",
                correctedMv / 1000.0f, percent,
                telemetry.receiverCurrentMa / 1000.0f,
                (unsigned long)telemetry.receiverCapacityMah);
        }
        addCard(
            cardCount,
            "RECEIVER POWER",
            text,
            UI_TELEMETRY_ACTION_RX_POWER
        );
    }

    if (telemetry.online && telemetry.gpsSeen) {
        if (telemetry.satellites > 0) {
            snprintf(text, sizeof(text),
                "SATS  %u   SPEED  %.1f %s\nALT  %.0f %s   HDG  %.1f deg",
                telemetry.satellites,
                TelemetryUnits::speed(telemetry.groundSpeedDeciKph),
                TelemetryUnits::speedUnit(),
                TelemetryUnits::altitude(telemetry.altitudeM),
                TelemetryUnits::altitudeUnit(),
                telemetry.headingCentiDeg / 100.0f);
        } else {
            snprintf(text, sizeof(text),
                "SEARCHING FOR FIX\nSATS  %u   SPEED  --.- %s",
                telemetry.satellites, TelemetryUnits::speedUnit());
        }
        addCard(
            cardCount,
            "GPS",
            text,
            UI_TELEMETRY_ACTION_SPEED_RUN
        );
    }

    if (telemetry.online && telemetry.varioSeen) {
        snprintf(text, sizeof(text),
            "VERTICAL SPEED\n%+.2f %s",
            TelemetryUnits::verticalSpeed(telemetry.verticalSpeedCms),
            TelemetryUnits::verticalSpeedUnit());
        addCard(cardCount, "VARIO", text);
    }

    if (telemetry.online && telemetry.attitudeSeen) {
        const float toDegrees = 57.2957795f / 10000.0f;
        snprintf(text, sizeof(text),
            "PITCH  %+.1f   ROLL  %+.1f deg\nYAW  %+.1f deg",
            telemetry.pitchRadX10000 * toDegrees,
            telemetry.rollRadX10000 * toDegrees,
            telemetry.yawRadX10000 * toDegrees);
        addCard(cardCount, "ORIENTATION", text);
    }

    if (telemetry.online && telemetry.flightModeSeen) {
        snprintf(text, sizeof(text), "CURRENT MODE\n%s", telemetry.flightMode);
        addCard(cardCount, "FLIGHT MODE", text);
    }

    if (telemetry.online &&
        (telemetry.temperatureSeen || telemetry.rpmSeen)) {
        char temperature[20];
        if (telemetry.temperatureSeen) {
            TelemetryUnits::formatTemperature(
                telemetry.temperatureDeciC,
                temperature,
                sizeof(temperature));
        } else {
            snprintf(temperature, sizeof(temperature), "--");
        }
        if (telemetry.rpmSeen) {
            snprintf(text, sizeof(text), "TEMP  %s\nRPM  %lu",
                temperature, (unsigned long)telemetry.motorRpm);
        } else {
            snprintf(text, sizeof(text), "TEMP  %s\nRPM  --", temperature);
        }
        addCard(cardCount, "MOTOR / ESC", text);
    }

    finishCards(
        cardCount,
        "SESSION LOG",
        UI_TELEMETRY_ACTION_SESSION_LOG,
        false
    );
}

void UiTelemetryOverviewView_showSession(
    const TelemetrySessionSnapshot &session
) {
    if (container == nullptr) return;
    char text[96];
    int cardCount = 0;

    const uint32_t hours = session.durationSeconds / 3600U;
    const uint32_t minutes = (session.durationSeconds / 60U) % 60U;
    const uint32_t seconds = session.durationSeconds % 60U;
    const char *sessionState = session.sampleCount == 0
        ? "WAITING FOR LINK"
        : (session.active ? "RECORDING" : "LINK PAUSED");
    if (hours > 0) {
        snprintf(text, sizeof(text), "%lu:%02lu:%02lu\n%s",
            (unsigned long)hours,
            (unsigned long)minutes,
            (unsigned long)seconds,
            sessionState);
    } else {
        snprintf(text, sizeof(text), "%02lu:%02lu\n%s",
            (unsigned long)minutes,
            (unsigned long)seconds,
            sessionState);
    }
    addCard(cardCount, "DURATION", text);

    snprintf(text, sizeof(text), "%.1f %s\nPEAK RECORDED SPEED",
        TelemetryUnits::speed(session.maximumSpeedDeciKph),
        TelemetryUnits::speedUnit());
    addCard(cardCount, "MAX SPEED", text);

    char distance[24];
    TelemetryUnits::formatDistance(session.distanceM, distance, sizeof(distance));
    snprintf(text, sizeof(text), "%s\nESTIMATED DISTANCE", distance);
    addCard(cardCount, "DISTANCE", text);

    if (session.sampleCount > 0) {
        snprintf(text, sizeof(text), "RSSI  %d dBm\nLQ  %u%%",
            session.minimumRssi, session.minimumLinkQuality);
    } else {
        snprintf(text, sizeof(text), "NO SAMPLES\nRSSI  --   LQ  --%%");
    }
    addCard(cardCount, "MIN LINK", text);

    finishCards(
        cardCount,
        "RUN HISTORY",
        UI_TELEMETRY_ACTION_RUN_HISTORY,
        true,
        false,
        "RESET SESSION",
        UI_TELEMETRY_ACTION_RESET_SESSION
    );
}

void UiTelemetryOverviewView_showSpeedRun(
    const TelemetryState &telemetry,
    const TelemetrySessionSnapshot &session
) {
    if (container == nullptr) return;
    char text[96];
    char distance[24];
    int cardCount = 0;

    const bool gpsFix = telemetry.online && telemetry.gpsSeen &&
        telemetry.satellites > 0;
    if (gpsFix) {
        snprintf(text, sizeof(text), "%.1f %s\nCURRENT GPS SPEED",
            TelemetryUnits::speed(telemetry.groundSpeedDeciKph),
            TelemetryUnits::speedUnit());
    } else {
        snprintf(text, sizeof(text), "--.- %s\nWAITING FOR GPS FIX",
            TelemetryUnits::speedUnit());
    }
    addCard(cardCount, "CURRENT SPEED", text);

    snprintf(text, sizeof(text), "%.1f %s\nPEAK THIS SESSION",
        TelemetryUnits::speed(session.maximumSpeedDeciKph),
        TelemetryUnits::speedUnit());
    addCard(cardCount, "MAX SPEED", text);

    if (session.zeroTo50Ms > 0) {
        snprintf(text, sizeof(text), "%.2f sec\nLATEST COMPLETE RUN",
            session.zeroTo50Ms / 1000.0f);
    } else {
        snprintf(text, sizeof(text), "--.-- sec\nSTART FROM A STOP");
    }
    addCard(cardCount, TelemetryUnits::imperial() ? "0-31 mph" : "0-50 km/h", text);

    if (session.zeroTo100Ms > 0) {
        snprintf(text, sizeof(text), "%.2f sec\nLATEST COMPLETE RUN",
            session.zeroTo100Ms / 1000.0f);
    } else if (session.accelerationActive) {
        snprintf(text, sizeof(text), "RUNNING\nACCELERATION ACTIVE");
    } else {
        snprintf(text, sizeof(text), "--.-- sec\nSTART FROM A STOP");
    }
    addCard(cardCount, TelemetryUnits::imperial() ? "0-62 mph" : "0-100 km/h", text);

    TelemetryUnits::formatDistance(session.distanceM, distance, sizeof(distance));
    snprintf(text, sizeof(text), "%s\nSESSION DISTANCE", distance);
    addCard(cardCount, "DISTANCE", text);

    if (telemetry.online && telemetry.gpsSeen) {
        snprintf(text, sizeof(text), "SATS  %u\n%s",
            telemetry.satellites,
            gpsFix ? "GPS FIX READY" : "SEARCHING FOR FIX");
    } else {
        snprintf(text, sizeof(text), "NO GPS DATA\nCHECK RECEIVER SENSOR");
    }
    addCard(cardCount, "GPS STATUS", text);

    finishCards(
        cardCount,
        "LAP TIMER",
        UI_TELEMETRY_ACTION_LAP_TIMER,
        false,
        true,
        "RUN HISTORY",
        UI_TELEMETRY_ACTION_RUN_HISTORY,
        "RESET RUN",
        UI_TELEMETRY_ACTION_RESET_SPEED_RUN
    );
}

void UiTelemetryOverviewView_showLapTimer(
    const GpsLapTimerSnapshot &snapshot
) {
    if (container == nullptr) return;
    char text[112];
    char timeText[24];
    int cardCount = 0;

    formatLapTime(snapshot.currentLapMs, timeText, sizeof(timeText));
    snprintf(
        text,
        sizeof(text),
        "%s\n%s",
        timeText,
        snapshot.timing ? "TIMING ACTIVE" : "WAITING FOR START"
    );
    addCard(cardCount, "CURRENT LAP", text);

    formatLapTime(snapshot.lastLapMs, timeText, sizeof(timeText));
    snprintf(text, sizeof(text), "%s\nMOST RECENT LAP", timeText);
    addCard(cardCount, "LAST LAP", text);

    formatLapTime(snapshot.bestLapMs, timeText, sizeof(timeText));
    snprintf(text, sizeof(text), "%s\nFASTEST THIS SESSION", timeText);
    addCard(cardCount, "BEST LAP", text);

    snprintf(
        text,
        sizeof(text),
        "%u\nCOMPLETED THIS SESSION",
        snapshot.lapCount
    );
    addCard(cardCount, "LAPS", text);

    if (!snapshot.gateSet) {
        snprintf(text, sizeof(text), "NOT SET\nDRIVE THROUGH AND SET GATE");
    } else if (snapshot.timing) {
        char gateHalfWidth[20];
        TelemetryUnits::formatDistance(
            15U, gateHalfWidth, sizeof(gateHalfWidth));
        snprintf(text, sizeof(text), "ACTIVE\n%s HALF-WIDTH", gateHalfWidth);
    } else {
        snprintf(text, sizeof(text), "ARMED\nCROSS IN THE SAVED DIRECTION");
    }
    addCard(cardCount, "START / FINISH", text);

    if (snapshot.gpsReady) {
        snprintf(
            text,
            sizeof(text),
            "SATS  %u   %.1f %s\nGPS FIX READY",
            snapshot.satellites,
            TelemetryUnits::speed(snapshot.speedDeciKph),
            TelemetryUnits::speedUnit()
        );
    } else {
        snprintf(
            text,
            sizeof(text),
            "SATS  %u\nWAITING FOR 4+ SATELLITES",
            snapshot.satellites
        );
    }
    addCard(cardCount, "GPS STATUS", text);

    finishCards(
        cardCount,
        "SPEED RUN",
        UI_TELEMETRY_ACTION_SPEED_RUN_TAB,
        false,
        false,
        "SET GATE",
        UI_TELEMETRY_ACTION_SET_LAP_GATE,
        "RESET LAPS",
        UI_TELEMETRY_ACTION_RESET_LAPS,
        true
    );
}

bool UiTelemetryOverviewView_isShowingSession() {
    return showingSession;
}

bool UiTelemetryOverviewView_isShowingSpeedRun() {
    return showingSpeedRun;
}

bool UiTelemetryOverviewView_isShowingLapTimer() {
    return showingLapTimer;
}

void UiTelemetryOverviewView_hide() {
    pressedAction = -1;
    pressedCard = -1;
    UiTheme::setVisible(container, false);
}

bool UiTelemetryOverviewView_isVisible() {
    return container != nullptr &&
        !lv_obj_has_flag(container, LV_OBJ_FLAG_HIDDEN);
}

void UiTelemetryOverviewView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
    showingSession = false;
    showingSpeedRun = false;
    showingLapTimer = false;
}
