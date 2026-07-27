#include "FirmwareUpdateEditor.h"

#include <string.h>

#include "FirmwareUpdateManager.h"
#include "FirmwareUpdateView.h"
#include "SourceTxUpdater.h"
#include "UiGlobalActions.h"
#include "UiManager.h"
#include "UiModelRenameView.h"

namespace {

FirmwareUpdateEditor_NavigateFn navigateFn = nullptr;
FirmwareUpdateEditor_RedrawFn redrawFn = nullptr;
int selected = 4;
uint8_t selectedNetwork = 0;
char selectedSsid[33] = {0};
char password[64] = {0};
uint8_t passwordCursor = 0;
bool entryConfirmation = false;
bool installConfirmation = false;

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
    if (snapshot.state == SOURCE_UPDATE_AVAILABLE) return 3;
    return 0;
}

void closeConfirmation() {
    entryConfirmation = false;
    installConfirmation = false;
    UiManager_hideConfirmation();
}

void showEntryConfirmation() {
    entryConfirmation = true;
    installConfirmation = false;
    redraw();
}

void enterUpdateMode() {
    closeConfirmation();
    if (!FirmwareUpdateManager_capabilities().wireless ||
        !SourceTxUpdater_start()) {
        redraw();
        return;
    }
    selected = 0;
    navigate(SCREEN_TX_UPDATE_WIFI);
}

void leaveUpdateMode() {
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    if (busy(snapshot.state)) return;
    SourceTxUpdater_stop();
    memset(password, 0, sizeof(password));
    passwordCursor = 0;
    navigate(SCREEN_TX_ABOUT);
}

void beginPassword(uint8_t networkIndex) {
    SourceTxWifiNetwork network;
    if (!SourceTxUpdater_network(networkIndex, network)) return;
    selectedNetwork = networkIndex;
    snprintf(selectedSsid, sizeof(selectedSsid), "%s", network.ssid);
    memset(password, 0, sizeof(password));
    passwordCursor = 0;
    navigate(SCREEN_TX_UPDATE_PASSWORD);
}

void connectSelected() {
    if (SourceTxUpdater_connect(selectedNetwork, password)) {
        memset(password, 0, sizeof(password));
        passwordCursor = 0;
        selected = 0;
        navigate(SCREEN_TX_UPDATE_WIFI);
    }
}

void selectNetwork(uint8_t index) {
    SourceTxWifiNetwork network;
    if (!SourceTxUpdater_network(index, network)) return;
    if (network.secured) beginPassword(index);
    else {
        selectedNetwork = index;
        SourceTxUpdater_connect(index, "");
        selected = 0;
        redraw();
    }
}

void showInstallConfirmation() {
    installConfirmation = true;
    entryConfirmation = false;
    redraw();
}

void confirmInstall() {
    closeConfirmation();
    SourceTxUpdater_install();
    selected = 0;
    redraw();
}

void activateFlow(int row) {
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    if (snapshot.state == SOURCE_UPDATE_NETWORKS_READY) {
        if (row < snapshot.networkCount) selectNetwork((uint8_t)row);
        else if (row == snapshot.networkCount) {
            SourceTxUpdater_scan();
            selected = 0;
            redraw();
        }
    } else if (snapshot.state == SOURCE_UPDATE_CONNECTED) {
        if (row == 0) SourceTxUpdater_check();
        else if (row == 1) SourceTxUpdater_scan();
        selected = 0;
        redraw();
    } else if (snapshot.state == SOURCE_UPDATE_AVAILABLE) {
        if (row == 0) showInstallConfirmation();
        else if (row == 1) leaveUpdateMode();
        else if (row == 2) {
            SourceTxUpdater_scan();
            selected = 0;
            redraw();
        }
    } else if (snapshot.state == SOURCE_UPDATE_CURRENT) {
        if (row == 0) SourceTxUpdater_check();
        else if (row == 1) SourceTxUpdater_scan();
        selected = 0;
        redraw();
    } else if (snapshot.state == SOURCE_UPDATE_FAILED) {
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
    redraw();
}

void handlePasswordAction(int action) {
    if (action >= 32 && action <= 126) {
        insertPasswordCharacter((char)action);
    } else if (action == UI_MODEL_RENAME_BACKSPACE) {
        erasePasswordCharacter();
    } else if (action == UI_MODEL_RENAME_CLEAR) {
        memset(password, 0, sizeof(password));
        passwordCursor = 0;
        redraw();
    } else if (action == UI_MODEL_RENAME_CURSOR_LEFT) {
        if (passwordCursor > 0) passwordCursor--;
        redraw();
    } else if (action == UI_MODEL_RENAME_CURSOR_RIGHT) {
        const size_t length = strnlen(password, sizeof(password));
        if (passwordCursor < length) passwordCursor++;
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
    selected = 4;
    entryConfirmation = false;
    installConfirmation = false;
    navigate(SCREEN_TX_UPDATE);
}

bool FirmwareUpdateEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_TX_UPDATE ||
        screen == SCREEN_TX_UPDATE_WIFI ||
        screen == SCREEN_TX_UPDATE_PASSWORD;
}

void FirmwareUpdateEditor_render(UiScreen screen) {
    if (screen == SCREEN_TX_UPDATE) {
        FirmwareUpdateView_showHome(selected);
        if (entryConfirmation) {
            UiManager_showConfirmation(
                "ENTER UPDATE MODE",
                "RADIO CONTROL OUTPUT WILL STOP UNTIL UPDATE MODE IS CLOSED.",
                "ENTER",
                true,
                false
            );
        }
        return;
    }
    if (screen == SCREEN_TX_UPDATE_PASSWORD) {
        FirmwareUpdateView_showPassword(
            selectedSsid,
            password,
            passwordCursor
        );
        return;
    }
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    const int count = flowActionCount(snapshot);
    if (count > 0 && selected >= count) selected = count - 1;
    if (selected < 0) selected = 0;
    FirmwareUpdateView_showFlow(snapshot, selected);
    if (installConfirmation) {
        char message[96];
        snprintf(
            message,
            sizeof(message),
            "INSTALL SOURCETX v%s?\nDO NOT POWER OFF DURING INSTALLATION.",
            snapshot.availableVersion
        );
        UiManager_showConfirmation(
            "INSTALL UPDATE",
            message,
            "INSTALL",
            true,
            false
        );
    }
}

void FirmwareUpdateEditor_handleBack(UiScreen screen) {
    if (entryConfirmation || installConfirmation) {
        closeConfirmation();
        redraw();
        return;
    }
    if (screen == SCREEN_TX_UPDATE_PASSWORD) {
        memset(password, 0, sizeof(password));
        passwordCursor = 0;
        navigate(SCREEN_TX_UPDATE_WIFI);
    } else if (screen == SCREEN_TX_UPDATE_WIFI) {
        leaveUpdateMode();
    } else {
        navigate(SCREEN_TX_ABOUT);
    }
}

void FirmwareUpdateEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (entryConfirmation) {
        if (left) {
            closeConfirmation();
            redraw();
        } else if (mid || right) enterUpdateMode();
        return;
    }
    if (installConfirmation) {
        if (left) {
            closeConfirmation();
            redraw();
        } else if (mid || right) confirmInstall();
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
        } else if (mid) connectSelected();
        return;
    }
    if (screen == SCREEN_TX_UPDATE) {
        if ((mid || right) && selected == 4 &&
            FirmwareUpdateManager_capabilities().wireless) {
            showEntryConfirmation();
        }
        return;
    }
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    const int count = flowActionCount(snapshot);
    if (count <= 0) return;
    if (up) selected = selected <= 0 ? count - 1 : selected - 1;
    else if (down) selected = selected >= count - 1 ? 0 : selected + 1;
    if (up || down) redraw();
    else if (mid || right) activateFlow(selected);
}

void FirmwareUpdateEditor_handleTouch(UiScreen screen, int itemOrAction) {
    if (entryConfirmation || installConfirmation) {
        if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CONFIRM) {
            if (entryConfirmation) enterUpdateMode();
            else confirmInstall();
        } else if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CANCEL) {
            closeConfirmation();
            redraw();
        }
        return;
    }
    if (screen == SCREEN_TX_UPDATE_PASSWORD) {
        if (itemOrAction == UI_GLOBAL_ACTION_SAVE) connectSelected();
        else handlePasswordAction(itemOrAction);
        return;
    }
    if (screen == SCREEN_TX_UPDATE) {
        if (itemOrAction == 4 &&
            FirmwareUpdateManager_capabilities().wireless) {
            selected = 4;
            showEntryConfirmation();
        }
        return;
    }
    const SourceTxUpdateSnapshot snapshot = SourceTxUpdater_snapshot();
    const int count = flowActionCount(snapshot);
    if (itemOrAction < 0 || itemOrAction >= count) return;
    selected = itemOrAction;
    activateFlow(selected);
}

void FirmwareUpdateEditor_handleFocus(UiScreen screen, int itemIndex) {
    if (screen == SCREEN_TX_UPDATE) {
        if (itemIndex >= 0 && itemIndex < 5) selected = itemIndex;
        return;
    }
    if (screen != SCREEN_TX_UPDATE_WIFI) return;
    const int count = flowActionCount(SourceTxUpdater_snapshot());
    if (itemIndex >= 0 && itemIndex < count) selected = itemIndex;
}
