#include "RecoveryUpdateUi.h"

#include <Arduino.h>
#include <lvgl.h>
#include <stdio.h>
#include <string.h>

#include "Config.h"
#include "CoreHardwareSettings.h"
#include "DisplayConfig.h"
#include "DisplayHardware.h"
#include "FirmwareInfo.h"
#include "FirmwareUpdateView.h"
#include "I2cBus.h"
#include "RecoverySettings.h"
#include "SourceTxUpdater.h"
#include "TouchController.h"
#include "DisplayOrientation.h"
#include "UiConfirmDialogView.h"
#include "UiGlobalActions.h"
#include "UiModelRenameView.h"
#include "UiTheme.h"

namespace {

enum RecoveryDialog : uint8_t {
    RECOVERY_DIALOG_NONE = 0,
    RECOVERY_DIALOG_EXIT,
    RECOVERY_DIALOG_EXITING,
    RECOVERY_DIALOG_SAVE_PASSWORD,
    RECOVERY_DIALOG_INSTALL,
    RECOVERY_DIALOG_BATTERY_LOW,
    RECOVERY_DIALOG_SKIP,
    RECOVERY_DIALOG_FAILURE
};

DisplayDriver &display = DisplayHardware;
uint16_t drawBuffer[DISPLAY_WIDTH * 60];
lv_obj_t *screen = nullptr;
lv_obj_t *header = nullptr;
lv_obj_t *backButton = nullptr;
lv_obj_t *batteryLabel = nullptr;
lv_point_t lastTouch = {0, 0};
bool displayTransaction = false;

RecoveryDialog dialog = RECOVERY_DIALOG_NONE;
uint8_t selectedNetwork = 0;
char selectedSsid[33] = {0};
char password[64] = {0};
uint8_t passwordCursor = 0;
bool passwordVisible = false;
bool selectedPasswordWasSaved = false;
bool passwordScreen = false;
SourceTxUpdateSnapshot lastSnapshot;
bool snapshotReady = false;
bool failureAcknowledged = false;
uint32_t batteryRefreshAtMs = 0;
int selectedAction = 0;

struct NavButton {
    int8_t pin = -1;
    bool rawPressed = false;
    bool pressed = false;
    uint32_t changedAtMs = 0;
};

NavButton navButtons[5];

uint32_t lvMillis() { return millis(); }

void flushDisplay(
    lv_display_t *lvDisplay,
    const lv_area_t *area,
    uint8_t *pixels
) {
    const uint32_t width = lv_area_get_width(area);
    const uint32_t height = lv_area_get_height(area);
    if (!displayTransaction) {
        display.startWrite();
        displayTransaction = true;
    }
    display.setAddrWindow(area->x1, area->y1, width, height);
    display.writePixels(reinterpret_cast<const uint16_t *>(pixels),
        width * height);
    if (lv_display_flush_is_last(lvDisplay)) {
        display.endWrite();
        displayTransaction = false;
    }
    lv_display_flush_ready(lvDisplay);
}

void readTouch(lv_indev_t *, lv_indev_data_t *data) {
    TouchPoint point;
    if (TouchController_read(point) && point.pressed) {
        lastTouch.x = point.x;
        lastTouch.y = point.y;
        data->point = lastTouch;
        data->state = LV_INDEV_STATE_PRESSED;
        return;
    }
    data->point = lastTouch;
    data->state = LV_INDEV_STATE_RELEASED;
}

void showFlow();

bool busy(SourceTxUpdateState state) {
    return state == SOURCE_UPDATE_CHECKING ||
        state == SOURCE_UPDATE_DOWNLOADING ||
        state == SOURCE_UPDATE_VERIFYING ||
        state == SOURCE_UPDATE_SUCCESS;
}

int actionCount(const SourceTxUpdateSnapshot &snapshot) {
    if (snapshot.state == SOURCE_UPDATE_NETWORKS_READY) {
        return snapshot.networkCount + 1;
    }
    if (snapshot.state == SOURCE_UPDATE_CONNECTED ||
        snapshot.state == SOURCE_UPDATE_CURRENT ||
        snapshot.state == SOURCE_UPDATE_FAILED) {
        return 2;
    }
    return 0;
}

void closeDialog() {
    dialog = RECOVERY_DIALOG_NONE;
    UiConfirmDialogView_hide();
}

void returnToSourceTx() {
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    if (snapshot.state == SOURCE_UPDATE_CHECKING ||
        snapshot.state == SOURCE_UPDATE_DOWNLOADING ||
        snapshot.state == SOURCE_UPDATE_VERIFYING ||
        snapshot.state == SOURCE_UPDATE_SUCCESS) return;
    dialog = RECOVERY_DIALOG_EXIT;
    UiConfirmDialogView_showChoices(
        "EXIT UPDATE MODE?",
        "WI-FI WILL TURN OFF AND SOURCETX WILL RESTART.",
        "EXIT",
        "STAY",
        false,
        true,
        false
    );
}

void handleBack(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    if (passwordScreen) {
        passwordScreen = false;
        UiModelRenameView_hide();
        showFlow();
        return;
    }
    returnToSourceTx();
}

void clearPassword() {
    memset(password, 0, sizeof(password));
    passwordCursor = 0;
    passwordVisible = false;
    selectedPasswordWasSaved = false;
}

void showPassword() {
    passwordScreen = true;
    FirmwareUpdateView_hide();
    FirmwareUpdateView_showPassword(
        selectedSsid,
        password,
        passwordCursor,
        passwordVisible
    );
}

void connectSelected(bool remember) {
    closeDialog();
    passwordScreen = false;
    UiModelRenameView_hide();
    SourceTxUpdater_connect(selectedNetwork, password, remember);
    clearPassword();
    showFlow();
}

void requestPasswordConnection() {
    if (selectedPasswordWasSaved) {
        connectSelected(false);
        return;
    }
    dialog = RECOVERY_DIALOG_SAVE_PASSWORD;
    UiConfirmDialogView_showChoices(
        "SAVE WI-FI PASSWORD?",
        "SAVE THIS NETWORK FOR FASTER FUTURE UPDATES?",
        "SAVE",
        "NOT NOW",
        true,
        false,
        false
    );
}

void beginPassword(uint8_t index) {
    SourceTxWifiNetwork network;
    if (!SourceTxUpdater_network(index, network)) return;
    selectedNetwork = index;
    snprintf(selectedSsid, sizeof(selectedSsid), "%s", network.ssid);
    clearPassword();
    if (SourceTxUpdater_savedPassword(index, password, sizeof(password))) {
        passwordCursor = (uint8_t)strnlen(password, sizeof(password));
        selectedPasswordWasSaved = true;
    }
    showPassword();
}

void activateFlow(int action) {
    selectedAction = action;
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    if (snapshot.state == SOURCE_UPDATE_NETWORKS_READY) {
        if (action < snapshot.networkCount) {
            SourceTxWifiNetwork network;
            if (!SourceTxUpdater_network((uint8_t)action, network)) return;
            if (network.secured) {
                beginPassword((uint8_t)action);
                return;
            }
            SourceTxUpdater_connect((uint8_t)action, "", false);
        } else if (action == snapshot.networkCount) {
            SourceTxUpdater_scan();
        }
    } else if (snapshot.state == SOURCE_UPDATE_CONNECTED ||
        snapshot.state == SOURCE_UPDATE_CURRENT) {
        if (action == 0) SourceTxUpdater_check();
        else if (action == 1) SourceTxUpdater_scan();
    } else if (snapshot.state == SOURCE_UPDATE_FAILED) {
        if (action == 0) {
            if (snapshot.connected) SourceTxUpdater_check();
            else SourceTxUpdater_scan();
        } else if (action == 1) {
            if (snapshot.connected) SourceTxUpdater_scan();
            else returnToSourceTx();
        }
    }
    showFlow();
}

void handleKeyboard(int action) {
    const size_t length = strnlen(password, sizeof(password));
    if (action >= 32 && action <= 126 && length < sizeof(password) - 1) {
        if (passwordCursor > length) passwordCursor = (uint8_t)length;
        memmove(&password[passwordCursor + 1], &password[passwordCursor],
            length - passwordCursor + 1);
        password[passwordCursor++] = (char)action;
        selectedPasswordWasSaved = false;
    } else if (action == UI_MODEL_RENAME_BACKSPACE && passwordCursor > 0) {
        memmove(&password[passwordCursor - 1], &password[passwordCursor],
            length - passwordCursor + 1);
        passwordCursor--;
        selectedPasswordWasSaved = false;
    } else if (action == UI_MODEL_RENAME_CURSOR_LEFT && passwordCursor > 0) {
        passwordCursor--;
    } else if (action == UI_MODEL_RENAME_CURSOR_RIGHT &&
        passwordCursor < length) {
        passwordCursor++;
    } else if (action == UI_MODEL_RENAME_TOGGLE_PASSWORD) {
        passwordVisible = !passwordVisible;
    } else if (action == UI_GLOBAL_ACTION_SAVE) {
        requestPasswordConnection();
        return;
    }
    showPassword();
}

void handleDialog(int action) {
    const bool confirm = action == UI_GLOBAL_ACTION_DIALOG_CONFIRM ||
        action == UI_GLOBAL_ACTION_DIALOG_OK;
    const RecoveryDialog active = dialog;
    if (active == RECOVERY_DIALOG_EXITING) return;
    if (active == RECOVERY_DIALOG_EXIT && confirm) {
        dialog = RECOVERY_DIALOG_EXITING;
        UiConfirmDialogView_showStatus(
            "EXIT UPDATE MODE",
            "EXITING UPDATE MODE...",
            -1
        );
        lv_refr_now(nullptr);
        SourceTxUpdater_stop();
        return;
    }
    closeDialog();
    if (active == RECOVERY_DIALOG_EXIT) {
        return;
    } else if (active == RECOVERY_DIALOG_SAVE_PASSWORD) {
        connectSelected(confirm);
        return;
    } else if (active == RECOVERY_DIALOG_INSTALL) {
        if (confirm) {
            const RecoveryBatterySnapshot battery =
                RecoverySettings_battery();
            if (battery.installBlocked) {
                dialog = RECOVERY_DIALOG_BATTERY_LOW;
                UiConfirmDialogView_show(
                    "BATTERY TOO LOW",
                    "CHARGE THE TRANSMITTER OR SELECT ITS BATTERY CELL COUNT BEFORE UPDATING.",
                    "OK",
                    false,
                    true
                );
                return;
            }
            SourceTxUpdater_install();
        } else {
            dialog = RECOVERY_DIALOG_SKIP;
            UiConfirmDialogView_showChoices(
                "SKIP THIS UPDATE?",
                "THE UPDATE WILL REMAIN AVAILABLE FOR LATER INSTALLATION.",
                "NOT NOW",
                "GO BACK",
                false,
                true,
                false
            );
            return;
        }
    } else if (active == RECOVERY_DIALOG_SKIP) {
        if (confirm) {
            SourceTxUpdater_stop();
            return;
        }
    } else if (active == RECOVERY_DIALOG_FAILURE) {
        failureAcknowledged = true;
    }
    if (passwordScreen) showPassword();
    else showFlow();
}

bool changed(
    const SourceTxUpdateSnapshot &left,
    const SourceTxUpdateSnapshot &right
) {
    return left.state != right.state || left.connected != right.connected ||
        left.networkCount != right.networkCount ||
        left.progressPercent != right.progressPercent ||
        strcmp(left.ssid, right.ssid) != 0 ||
        strcmp(left.availableVersion, right.availableVersion) != 0 ||
        strcmp(left.message, right.message) != 0;
}

void showFlow() {
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    if (snapshot.state != SOURCE_UPDATE_FAILED) failureAcknowledged = false;
    passwordScreen = false;
    UiModelRenameView_hide();
    const int count = actionCount(snapshot);
    if (count > 0 && selectedAction >= count) selectedAction = count - 1;
    if (selectedAction < 0) selectedAction = 0;
    FirmwareUpdateView_showFlow(snapshot, selectedAction);
    if (snapshot.state == SOURCE_UPDATE_DOWNLOADING) {
        UiConfirmDialogView_showStatus(
            "DOWNLOADING UPDATE", snapshot.message, snapshot.progressPercent);
    } else if (snapshot.state == SOURCE_UPDATE_VERIFYING) {
        UiConfirmDialogView_showStatus(
            "VERIFYING UPDATE",
            "CHECKING SHA-256 AND RELEASE SIGNATURE",
            100
        );
    } else if (snapshot.state == SOURCE_UPDATE_SUCCESS) {
        char message[96];
        snprintf(message, sizeof(message),
            "SOURCETX v%s INSTALLED\nRESTARTING TRANSMITTER...",
            snapshot.availableVersion);
        UiConfirmDialogView_showStatus(
            "INSTALLATION SUCCESSFUL", message, 100);
    } else if (snapshot.state == SOURCE_UPDATE_AVAILABLE &&
        dialog == RECOVERY_DIALOG_NONE) {
        char message[112];
        snprintf(message, sizeof(message),
            "CURRENT  v%s\nNEW  v%s\nINSTALL SIGNED UPDATE?",
            snapshot.installedVersion,
            snapshot.availableVersion);
        dialog = RECOVERY_DIALOG_INSTALL;
        UiConfirmDialogView_showChoices(
            "NEW UPDATE AVAILABLE",
            message,
            "INSTALL",
            "NOT NOW",
            true,
            false,
            true
        );
    } else if (snapshot.state == SOURCE_UPDATE_FAILED &&
        !failureAcknowledged &&
        dialog == RECOVERY_DIALOG_NONE) {
        dialog = RECOVERY_DIALOG_FAILURE;
        UiConfirmDialogView_show(
            "UPDATE FAILED", snapshot.message, "OK", false, true);
    } else if (dialog == RECOVERY_DIALOG_NONE) {
        UiConfirmDialogView_hide();
    }
    lastSnapshot = snapshot;
    snapshotReady = true;
}

void buildHeader() {
    header = UiTheme::createPanel(screen, UiTheme::header());
    lv_obj_set_pos(header, 0, 0);
    lv_obj_set_size(header, DisplayConfig_width(), UI_HEADER_HEIGHT);

    backButton = UiTheme::createPanel(header, UiTheme::header());
    lv_obj_set_pos(backButton, 0, 0);
    lv_obj_set_size(backButton,
        DisplayConfig_isPortrait() ? 82 : 104, UI_HEADER_HEIGHT);
    lv_obj_add_flag(backButton, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(backButton, handleBack, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *backLabel = lv_label_create(backButton);
    lv_obj_set_style_text_font(backLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(backLabel, UiTheme::text(), 0);
    lv_label_set_text(backLabel, LV_SYMBOL_LEFT "  BACK");
    lv_obj_align(backLabel, LV_ALIGN_LEFT_MID, 12, 0);

    lv_obj_t *title = lv_label_create(header);
    lv_obj_set_style_text_font(title, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(title, UiTheme::text(), 0);
    lv_label_set_text(title, "SOFTWARE UPDATE");
    lv_obj_set_width(title, DisplayConfig_isPortrait() ? 126 : 248);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_center(title);

    batteryLabel = lv_label_create(header);
    lv_obj_set_style_text_font(batteryLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(batteryLabel, UiTheme::text(), 0);
    lv_label_set_text(batteryLabel, LV_SYMBOL_BATTERY_EMPTY " --.-V");
    lv_obj_align(batteryLabel, LV_ALIGN_RIGHT_MID, -12, 0);
}

void updateBatteryLabel() {
    if (batteryLabel == nullptr) return;
    const uint32_t now = millis();
    if (batteryRefreshAtMs != 0 &&
        static_cast<int32_t>(now - batteryRefreshAtMs) < 0) return;
    batteryRefreshAtMs = now + 500U;
    const RecoveryBatterySnapshot battery = RecoverySettings_battery();
    char text[28];
    if (battery.sensorOk) {
        snprintf(text, sizeof(text), LV_SYMBOL_BATTERY_FULL " %.2fV",
            battery.voltage);
    } else {
        snprintf(text, sizeof(text), LV_SYMBOL_BATTERY_EMPTY " --.-V");
    }
    lv_label_set_text(batteryLabel, text);
}

void configureNavigation(const CoreHardwareSettings &hardware) {
    const int8_t pins[5] = {
        hardware.navigationUpPin,
        hardware.navigationDownPin,
        hardware.navigationLeftPin,
        hardware.navigationRightPin,
        hardware.navigationConfirmPin
    };
    for (uint8_t index = 0; index < 5; index++) {
        navButtons[index].pin = pins[index];
        if (pins[index] < 0) continue;
        pinMode(pins[index], INPUT_PULLUP);
        const bool pressed = digitalRead(pins[index]) == LOW;
        navButtons[index].rawPressed = pressed;
        navButtons[index].pressed = pressed;
        navButtons[index].changedAtMs = millis();
    }
}

void handleNavigationPress(uint8_t button) {
    const bool up = button == 0;
    const bool down = button == 1;
    const bool left = button == 2;
    const bool right = button == 3;
    const bool confirm = button == 4;
    if (dialog != RECOVERY_DIALOG_NONE) {
        if (left) handleDialog(UI_GLOBAL_ACTION_DIALOG_CANCEL);
        else if (right || confirm) {
            handleDialog(UI_GLOBAL_ACTION_DIALOG_CONFIRM);
        }
        return;
    }
    if (passwordScreen) {
        if (left) {
            passwordScreen = false;
            UiModelRenameView_hide();
            showFlow();
        }
        else if (up) handleKeyboard('A');
        else if (down) handleKeyboard(UI_MODEL_RENAME_BACKSPACE);
        else if (right) handleKeyboard(UI_MODEL_RENAME_CURSOR_RIGHT);
        else if (confirm) handleKeyboard(UI_GLOBAL_ACTION_SAVE);
        return;
    }
    if (left) {
        returnToSourceTx();
        return;
    }
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    if (busy(snapshot.state)) return;
    const int count = actionCount(snapshot);
    if (count <= 0) return;
    if (up) selectedAction = selectedAction <= 0
        ? count - 1 : selectedAction - 1;
    else if (down) selectedAction = selectedAction >= count - 1
        ? 0 : selectedAction + 1;
    else if (right || confirm) {
        activateFlow(selectedAction);
        return;
    }
    showFlow();
}

void pollNavigation() {
    const uint32_t now = millis();
    for (uint8_t index = 0; index < 5; index++) {
        NavButton &button = navButtons[index];
        if (button.pin < 0) continue;
        const bool raw = digitalRead(button.pin) == LOW;
        if (raw != button.rawPressed) {
            button.rawPressed = raw;
            button.changedAtMs = now;
        }
        if (raw == button.pressed || now - button.changedAtMs < 30U) continue;
        button.pressed = raw;
        if (raw) handleNavigationPress(index);
    }
}

}  // namespace

bool RecoveryUpdateUi_begin() {
    const CoreHardwareSettings &hardware = CoreHardwareSettings_current();
    pinMode(hardware.displayBacklightPin, OUTPUT);
    digitalWrite(hardware.displayBacklightPin, LOW);
    TouchController_prepareBoot();

    DisplayHardwareConfig config;
    config.mosiPin = hardware.displayMosiPin;
    config.sclkPin = hardware.displaySclkPin;
    config.misoPin = hardware.displayMisoPin;
    config.csPin = hardware.displayCsPin;
    config.dcPin = hardware.displayDcPin;
    config.rstPin = hardware.displayResetPin;
    config.rotation = (uint8_t)DisplayOrientation_current();
    if (!display.init(config)) return false;
    display.fillScreen(0x0000);

    I2cBus_begin();
    RecoverySettings_begin();
    configureNavigation(hardware);

    lv_init();
    lv_tick_set_cb(lvMillis);
    lv_display_t *lvDisplay = lv_display_create(
        DisplayConfig_width(), DisplayConfig_height());
    if (lvDisplay == nullptr) return false;
    lv_display_set_flush_cb(lvDisplay, flushDisplay);
    lv_display_set_buffers(lvDisplay, drawBuffer, nullptr, sizeof(drawBuffer),
        LV_DISPLAY_RENDER_MODE_PARTIAL);
    screen = lv_scr_act();
    UiTheme::configure(
        RecoverySettings_theme(), RecoverySettings_accent());
    UiTheme::styleScreen(screen);

    if (TouchController_begin()) {
        lv_indev_t *input = lv_indev_create();
        lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(input, readTouch);
        lv_timer_t *timer = lv_indev_get_read_timer(input);
        if (timer != nullptr) lv_timer_set_period(timer, 10);
    }

    buildHeader();
    FirmwareUpdateView_begin(screen);
    UiModelRenameView_begin(screen);
    UiConfirmDialogView_begin(screen);
    FirmwareUpdateView_setActivateCallback(activateFlow);
    UiModelRenameView_setActivateCallback(handleKeyboard);
    UiConfirmDialogView_setActivateCallback(handleDialog);
    SourceTxUpdater_begin();
    SourceTxUpdater_start();
    showFlow();

    ledcAttach(hardware.displayBacklightPin,
        DISPLAY_PWM_FREQUENCY_HZ, DISPLAY_PWM_RESOLUTION_BITS);
    const uint32_t brightness =
        RecoverySettings_brightnessPercent() * 255UL / 100UL;
    ledcWrite(hardware.displayBacklightPin, brightness);
    updateBatteryLabel();
    lv_timer_handler();
    lv_refr_now(nullptr);
    return true;
}

void RecoveryUpdateUi_update() {
    SourceTxUpdater_update();
    pollNavigation();
    updateBatteryLabel();
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    if (!passwordScreen && dialog != RECOVERY_DIALOG_EXIT &&
        dialog != RECOVERY_DIALOG_EXITING &&
        dialog != RECOVERY_DIALOG_SAVE_PASSWORD &&
        (!snapshotReady || changed(snapshot, lastSnapshot))) {
        if (dialog == RECOVERY_DIALOG_FAILURE &&
            snapshot.state != SOURCE_UPDATE_FAILED) {
            closeDialog();
        }
        showFlow();
    }
    lv_timer_handler();
}
