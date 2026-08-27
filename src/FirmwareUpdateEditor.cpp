#include "FirmwareUpdateEditor.h"

#include <stdio.h>
#include <string.h>

#include "FirmwareInfo.h"
#include "BatterySafety.h"
#include "FirmwareUpdateManager.h"
#include "FirmwareUpdateView.h"
#include "SourceTxUpdater.h"
#include "UiGlobalActions.h"
#include "UiManager.h"
#include "UiModelRenameView.h"

namespace {

enum UpdateDialog : uint8_t {
    UPDATE_DIALOG_NONE = 0,
    UPDATE_DIALOG_ENTRY,
    UPDATE_DIALOG_ENTERING,
    UPDATE_DIALOG_EXIT,
    UPDATE_DIALOG_SAVE_PASSWORD,
    UPDATE_DIALOG_INSTALL_OFFER,
    UPDATE_DIALOG_SKIP_UPDATE,
    UPDATE_DIALOG_FAILURE,
    UPDATE_DIALOG_BATTERY_LOW,
    UPDATE_DIALOG_LAUNCH_FAILED
};

FirmwareUpdateEditor_NavigateFn navigateFn = nullptr;
FirmwareUpdateEditor_RedrawFn redrawFn = nullptr;
int selected = 0;
uint8_t selectedNetwork = 0;
char selectedSsid[33] = {0};
char password[64] = {0};
uint8_t passwordCursor = 0;
bool passwordVisible = false;
bool selectedPasswordWasSaved = false;
UpdateDialog dialog = UPDATE_DIALOG_NONE;
SourceTxUpdateState lastRenderedState = SOURCE_UPDATE_OFF;
SourceTxUpdateSnapshot renderedSnapshot;
bool snapshotRendered = false;
uint32_t lastSnapshotCheckMs = 0;
UiScreen returnScreen = SCREEN_TX_ABOUT;

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

bool busy(SourceTxUpdateState state) {
    return state == SOURCE_UPDATE_CHECKING ||
        state == SOURCE_UPDATE_DOWNLOADING ||
        state == SOURCE_UPDATE_VERIFYING ||
        state == SOURCE_UPDATE_SUCCESS;
}

int flowActionCount(const SourceTxUpdateSnapshot &snapshot) {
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

void clearPassword() {
    memset(password, 0, sizeof(password));
    passwordCursor = 0;
    passwordVisible = false;
    selectedPasswordWasSaved = false;
}

void closeDialog() {
    dialog = UPDATE_DIALOG_NONE;
    UiManager_hideConfirmation();
}

void enterUpdateMode() {
    if (!FirmwareUpdateManager_capabilities().wireless ||
        !SourceTxUpdater_start()) {
        dialog = UPDATE_DIALOG_LAUNCH_FAILED;
        redraw();
        return;
    }
    selected = 0;
    lastRenderedState = SOURCE_UPDATE_OFF;
    dialog = UPDATE_DIALOG_ENTERING;
    redraw();
}

void leaveUpdateMode() {
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    if (busy(snapshot.state)) return;
    closeDialog();
    SourceTxUpdater_stop();
    clearPassword();
    selectedSsid[0] = '\0';
    lastRenderedState = SOURCE_UPDATE_OFF;
    navigate(returnScreen);
}

void beginPassword(uint8_t networkIndex) {
    SourceTxWifiNetwork network;
    if (!SourceTxUpdater_network(networkIndex, network)) return;
    selectedNetwork = networkIndex;
    snprintf(selectedSsid, sizeof(selectedSsid), "%s", network.ssid);
    clearPassword();
    if (SourceTxUpdater_savedPassword(
            networkIndex,
            password,
            sizeof(password)
        )) {
        passwordCursor = (uint8_t)strnlen(password, sizeof(password));
        selectedPasswordWasSaved = true;
    }
    navigate(SCREEN_TX_UPDATE_PASSWORD);
}

void connectSelected(bool rememberPassword) {
    closeDialog();
    if (SourceTxUpdater_connect(
            selectedNetwork,
            password,
            rememberPassword
        )) {
        clearPassword();
        selected = 0;
        navigate(SCREEN_TX_UPDATE_WIFI);
    }
}

void requestPasswordConnection() {
    if (selectedPasswordWasSaved) {
        connectSelected(false);
        return;
    }
    dialog = UPDATE_DIALOG_SAVE_PASSWORD;
    redraw();
}

void selectNetwork(uint8_t index) {
    SourceTxWifiNetwork network;
    if (!SourceTxUpdater_network(index, network)) return;
    if (network.secured) {
        beginPassword(index);
    } else {
        selectedNetwork = index;
        SourceTxUpdater_connect(index, "", false);
        selected = 0;
        redraw();
    }
}

void confirmInstall() {
    const BatterySafetySnapshot battery = BatterySafety_snapshot();
    if (battery.sensorOk &&
        (battery.level == BATTERY_ALARM_CRITICAL || battery.percent < 15)) {
        dialog = UPDATE_DIALOG_BATTERY_LOW;
        redraw();
        return;
    }
    closeDialog();
    SourceTxUpdater_install();
    selected = 0;
    redraw();
}

void activateFlow(int row) {
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    if (snapshot.state == SOURCE_UPDATE_NETWORKS_READY) {
        if (row < snapshot.networkCount) {
            selectNetwork((uint8_t)row);
        } else if (row == snapshot.networkCount) {
            SourceTxUpdater_scan();
            selected = 0;
            redraw();
        }
    } else if (snapshot.state == SOURCE_UPDATE_CONNECTED ||
        snapshot.state == SOURCE_UPDATE_CURRENT) {
        if (row == 0) SourceTxUpdater_check();
        else if (row == 1) SourceTxUpdater_scan();
        selected = 0;
        redraw();
    } else if (snapshot.state == SOURCE_UPDATE_FAILED) {
        closeDialog();
        if (row == 0) {
            if (snapshot.connected) SourceTxUpdater_check();
            else SourceTxUpdater_scan();
        } else if (row == 1) {
            if (snapshot.connected) SourceTxUpdater_scan();
            else leaveUpdateMode();
        }
        selected = 0;
        redraw();
    }
}

void insertPasswordCharacter(char character) {
    if (character < 32 || character > 126) return;
    const size_t length = strnlen(password, sizeof(password));
    if (length >= sizeof(password) - 1) return;
    if (passwordCursor > length) passwordCursor = (uint8_t)length;
    memmove(
        &password[passwordCursor + 1],
        &password[passwordCursor],
        length - passwordCursor + 1
    );
    password[passwordCursor++] = character;
    selectedPasswordWasSaved = false;
    redraw();
}

void erasePasswordCharacter() {
    const size_t length = strnlen(password, sizeof(password));
    if (passwordCursor == 0 || length == 0) return;
    memmove(
        &password[passwordCursor - 1],
        &password[passwordCursor],
        length - passwordCursor + 1
    );
    passwordCursor--;
    selectedPasswordWasSaved = false;
    redraw();
}

void handlePasswordAction(int action) {
    if (action >= 32 && action <= 126) {
        insertPasswordCharacter((char)action);
    } else if (action == UI_MODEL_RENAME_BACKSPACE) {
        erasePasswordCharacter();
    } else if (action == UI_MODEL_RENAME_CLEAR) {
        clearPassword();
        redraw();
    } else if (action == UI_MODEL_RENAME_CURSOR_LEFT) {
        if (passwordCursor > 0) passwordCursor--;
        redraw();
    } else if (action == UI_MODEL_RENAME_CURSOR_RIGHT) {
        const size_t length = strnlen(password, sizeof(password));
        if (passwordCursor < length) passwordCursor++;
        redraw();
    } else if (action == UI_MODEL_RENAME_TOGGLE_PASSWORD) {
        passwordVisible = !passwordVisible;
        redraw();
    }
}

void updateDialogForState(const SourceTxUpdateSnapshot &snapshot) {
    if (snapshot.state == lastRenderedState) return;
    const SourceTxUpdateState previous = lastRenderedState;
    lastRenderedState = snapshot.state;
    if (snapshot.state == SOURCE_UPDATE_AVAILABLE) {
        dialog = UPDATE_DIALOG_INSTALL_OFFER;
    } else if (snapshot.state == SOURCE_UPDATE_FAILED) {
        dialog = UPDATE_DIALOG_FAILURE;
    } else if (previous == SOURCE_UPDATE_FAILED &&
        dialog == UPDATE_DIALOG_FAILURE) {
        dialog = UPDATE_DIALOG_NONE;
    }
}

bool visibleStateChanged(
    const SourceTxUpdateSnapshot &left,
    const SourceTxUpdateSnapshot &right
) {
    return left.state != right.state ||
        left.active != right.active ||
        left.connected != right.connected ||
        left.networkCount != right.networkCount ||
        left.progressPercent != right.progressPercent ||
        strcmp(left.ssid, right.ssid) != 0 ||
        strcmp(left.availableVersion, right.availableVersion) != 0 ||
        strcmp(left.message, right.message) != 0;
}

void showActiveDialog(const SourceTxUpdateSnapshot &snapshot) {
    if (dialog == UPDATE_DIALOG_EXIT) {
        UiManager_showChoiceConfirmation(
            "EXIT UPDATE MODE?",
            "WI-FI WILL TURN OFF AND RADIO CONTROL WILL RESUME.",
            "EXIT",
            "STAY",
            false,
            true,
            false
        );
    } else if (dialog == UPDATE_DIALOG_SAVE_PASSWORD) {
        UiManager_showChoiceConfirmation(
            "SAVE WI-FI PASSWORD?",
            "SAVE THIS NETWORK FOR FASTER FUTURE UPDATES?",
            "SAVE",
            "NOT NOW",
            true,
            false,
            false
        );
    } else if (dialog == UPDATE_DIALOG_INSTALL_OFFER) {
        char message[112];
        snprintf(
            message,
            sizeof(message),
            "CURRENT  v%s\nNEW  v%s\nINSTALL SIGNED UPDATE?",
            SOURCETX_FIRMWARE_VERSION,
            snapshot.availableVersion
        );
        UiManager_showChoiceConfirmation(
            "NEW UPDATE AVAILABLE",
            message,
            "INSTALL",
            "NOT NOW",
            true,
            false,
            true
        );
    } else if (dialog == UPDATE_DIALOG_SKIP_UPDATE) {
        UiManager_showChoiceConfirmation(
            "SKIP THIS UPDATE?",
            "THE UPDATE WILL REMAIN AVAILABLE FOR LATER INSTALLATION.",
            "NOT NOW",
            "GO BACK",
            false,
            true,
            false
        );
    } else if (dialog == UPDATE_DIALOG_FAILURE) {
        UiManager_showConfirmation(
            "UPDATE FAILED",
            snapshot.message,
            "OK",
            false,
            true
        );
    } else if (dialog == UPDATE_DIALOG_BATTERY_LOW) {
        UiManager_showConfirmation(
            "BATTERY TOO LOW",
            "CHARGE THE TRANSMITTER BEFORE INSTALLING FIRMWARE.",
            "OK",
            false,
            true
        );
    } else if (dialog == UPDATE_DIALOG_LAUNCH_FAILED) {
        const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
        UiManager_showConfirmation(
            "UPDATE MODE UNAVAILABLE",
            snapshot.message[0] != '\0'
                ? snapshot.message
                : "RUN A COMPLETE FACTORY INSTALLATION TO ADD UPDATE MODE.",
            "OK",
            false,
            true
        );
    }
}

void handleDialogAction(bool confirm) {
    const UpdateDialog activeDialog = dialog;
    if (activeDialog == UPDATE_DIALOG_ENTRY) {
        if (confirm) enterUpdateMode();
        else {
            closeDialog();
            navigate(returnScreen);
        }
    } else if (activeDialog == UPDATE_DIALOG_EXIT) {
        if (confirm) leaveUpdateMode();
        else {
            closeDialog();
            redraw();
        }
    } else if (activeDialog == UPDATE_DIALOG_SAVE_PASSWORD) {
        connectSelected(confirm);
    } else if (activeDialog == UPDATE_DIALOG_INSTALL_OFFER) {
        if (confirm) confirmInstall();
        else {
            dialog = UPDATE_DIALOG_SKIP_UPDATE;
            redraw();
        }
    } else if (activeDialog == UPDATE_DIALOG_SKIP_UPDATE) {
        if (confirm) leaveUpdateMode();
        else {
            dialog = UPDATE_DIALOG_INSTALL_OFFER;
            redraw();
        }
    } else if (activeDialog == UPDATE_DIALOG_FAILURE ||
        activeDialog == UPDATE_DIALOG_BATTERY_LOW ||
        activeDialog == UPDATE_DIALOG_LAUNCH_FAILED) {
        closeDialog();
        if (activeDialog == UPDATE_DIALOG_BATTERY_LOW) {
            dialog = UPDATE_DIALOG_INSTALL_OFFER;
        } else if (activeDialog == UPDATE_DIALOG_LAUNCH_FAILED) {
            navigate(returnScreen);
            return;
        }
        redraw();
    }
}

}  // namespace

void FirmwareUpdateEditor_begin(
    FirmwareUpdateEditor_NavigateFn navigateCallback,
    FirmwareUpdateEditor_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

void FirmwareUpdateEditor_openFromAbout() {
    returnScreen = SCREEN_TX_ABOUT;
    selected = 0;
    dialog = UPDATE_DIALOG_ENTRY;
    lastRenderedState = SOURCE_UPDATE_OFF;
    navigate(SCREEN_TX_UPDATE);
}

void FirmwareUpdateEditor_openFromSettings(UiScreen returnDestination) {
    returnScreen = returnDestination;
    selected = 0;
    dialog = UPDATE_DIALOG_ENTRY;
    lastRenderedState = SOURCE_UPDATE_OFF;
    navigate(SCREEN_TX_UPDATE);
}

bool FirmwareUpdateEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_TX_UPDATE ||
        screen == SCREEN_TX_UPDATE_WIFI ||
        screen == SCREEN_TX_UPDATE_PASSWORD;
}

void FirmwareUpdateEditor_render(UiScreen screen) {
    if (screen == SCREEN_TX_UPDATE) {
        UiManager_showAbout(0);
        if (dialog == UPDATE_DIALOG_ENTRY) {
            UiManager_showConfirmation(
                "ENTER UPDATE MODE",
                "RADIO CONTROL OUTPUT WILL STOP UNTIL UPDATE MODE IS CLOSED.",
                "ENTER",
                true,
                false
            );
        } else if (dialog == UPDATE_DIALOG_ENTERING) {
            UiManager_showStatusDialog(
                "ENTER UPDATE MODE",
                "RESTARTING INTO UPDATE MODE...",
                -1
            );
        }
        return;
    }
    if (screen == SCREEN_TX_UPDATE_PASSWORD) {
        FirmwareUpdateView_showPassword(
            selectedSsid,
            password,
            passwordCursor,
            passwordVisible
        );
        if (dialog == UPDATE_DIALOG_SAVE_PASSWORD ||
            dialog == UPDATE_DIALOG_EXIT) {
            showActiveDialog(SourceTxUpdater_snapshot());
        }
        return;
    }

    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    renderedSnapshot = snapshot;
    snapshotRendered = true;
    updateDialogForState(snapshot);
    const int count = flowActionCount(snapshot);
    if (count > 0 && selected >= count) selected = count - 1;
    if (selected < 0) selected = 0;
    UiManager_showFirmwareUpdate(snapshot, selected);

    if (snapshot.state == SOURCE_UPDATE_DOWNLOADING) {
        UiManager_showStatusDialog(
            "DOWNLOADING UPDATE",
            snapshot.message,
            snapshot.progressPercent
        );
    } else if (snapshot.state == SOURCE_UPDATE_VERIFYING) {
        UiManager_showStatusDialog(
            "VERIFYING UPDATE",
            "CHECKING SHA-256 AND RELEASE SIGNATURE",
            100
        );
    } else if (snapshot.state == SOURCE_UPDATE_SUCCESS) {
        char message[96];
        snprintf(
            message,
            sizeof(message),
            "SOURCETX v%s INSTALLED\nRESTARTING TRANSMITTER...",
            snapshot.availableVersion
        );
        UiManager_showStatusDialog("INSTALLATION SUCCESSFUL", message, 100);
    } else {
        showActiveDialog(snapshot);
    }
}

void FirmwareUpdateEditor_handleBack(UiScreen screen) {
    if (screen == SCREEN_TX_UPDATE && dialog == UPDATE_DIALOG_ENTRY) {
        handleDialogAction(false);
        return;
    }
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    if (busy(snapshot.state)) return;
    dialog = UPDATE_DIALOG_EXIT;
    redraw();
}

void FirmwareUpdateEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (dialog != UPDATE_DIALOG_NONE) {
        if (left) handleDialogAction(false);
        else if (mid || right) handleDialogAction(true);
        return;
    }
    if (left) {
        FirmwareUpdateEditor_handleBack(screen);
        return;
    }
    if (screen == SCREEN_TX_UPDATE_PASSWORD) {
        if (up) insertPasswordCharacter('A');
        else if (down) erasePasswordCharacter();
        else if (right) {
            const size_t length = strnlen(password, sizeof(password));
            if (passwordCursor < length) passwordCursor++;
            redraw();
        } else if (mid) requestPasswordConnection();
        return;
    }
    if (screen == SCREEN_TX_UPDATE) return;
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    if (busy(snapshot.state)) return;
    const int count = flowActionCount(snapshot);
    if (count <= 0) return;
    if (up) selected = selected <= 0 ? count - 1 : selected - 1;
    else if (down) selected = selected >= count - 1 ? 0 : selected + 1;
    if (up || down) redraw();
    else if (mid || right) activateFlow(selected);
}

void FirmwareUpdateEditor_handleTouch(UiScreen screen, int itemOrAction) {
    if (dialog != UPDATE_DIALOG_NONE) {
        if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CONFIRM ||
            itemOrAction == UI_GLOBAL_ACTION_DIALOG_OK) {
            handleDialogAction(true);
        } else if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CANCEL) {
            handleDialogAction(false);
        }
        return;
    }
    if (screen == SCREEN_TX_UPDATE_PASSWORD) {
        if (itemOrAction == UI_GLOBAL_ACTION_SAVE) {
            requestPasswordConnection();
        } else {
            handlePasswordAction(itemOrAction);
        }
        return;
    }
    if (screen == SCREEN_TX_UPDATE) return;
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    if (busy(snapshot.state)) return;
    const int count = flowActionCount(snapshot);
    if (itemOrAction < 0 || itemOrAction >= count) return;
    selected = itemOrAction;
    activateFlow(selected);
}

void FirmwareUpdateEditor_handleFocus(UiScreen screen, int itemIndex) {
    if (screen != SCREEN_TX_UPDATE_WIFI) return;
    const int count = flowActionCount(SourceTxUpdater_snapshot());
    if (itemIndex >= 0 && itemIndex < count) selected = itemIndex;
}

void FirmwareUpdateEditor_update(UiScreen screen) {
    if (screen != SCREEN_TX_UPDATE_WIFI) return;
    const uint32_t now = millis();
    if (now - lastSnapshotCheckMs < 120U) return;
    lastSnapshotCheckMs = now;
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    if (!snapshotRendered || visibleStateChanged(snapshot, renderedSnapshot)) {
        redraw();
    }
}
