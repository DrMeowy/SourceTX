#include "CrsfCommandMenu.h"

#include <ctype.h>
#include <string.h>

#include "CrsfCommandManager.h"
#include "CrsfDeviceManager.h"
#include "CrsfParameterPolicy.h"
#include "InputManager.h"
#include "RuntimeSafety.h"
#include "StartupPreflight.h"
#include "UiManager.h"

namespace {

constexpr uint32_t COMMAND_HOLD_MS = 1500;
constexpr uint32_t WIFI_EXIT_RESCAN_DELAY_MS = 800;
constexpr size_t COMMAND_NAME_SIZE = 28;

CrsfCommandMenu_NavigateFn navigateFn = nullptr;
CrsfCommandMenu_RedrawFn redrawFn = nullptr;
uint8_t parameterId = 0;
char commandName[COMMAND_NAME_SIZE] = {0};
bool commandStarted = false;
bool requireRelease = true;
bool wifiCommand = false;
bool wifiActivationRequested = false;
bool wifiModeActive = false;
bool wifiExitRequested = false;
bool wifiRescanStarted = false;
bool commandProtected = false;
uint32_t holdStartedMs = 0;
uint32_t wifiExitRequestedMs = 0;
uint8_t holdProgress = 0;
uint32_t lastRefreshMs = 0;

void releaseProtectedCommand(bool requirePreflight) {
    if (!commandProtected) return;
    if (requirePreflight) StartupPreflight_requireRecheck();
    RuntimeSafety_setManagementInhibit(false);
    commandProtected = false;
}

void navigate(UiScreen destination) {
    if (navigateFn != nullptr) navigateFn(destination);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

bool getCommand(CrsfCommandSnapshot &command) {
    return
        CrsfCommandManager_getSnapshot(command) &&
        command.active &&
        command.parameterId == parameterId;
}

bool normalizedNameEquals(const char *left, const char *right) {
    if (left == nullptr || right == nullptr) return false;
    while (true) {
        while (*left == ' ' || *left == '-' || *left == '_') left++;
        while (*right == ' ' || *right == '-' || *right == '_') right++;
        const unsigned char leftChar = (unsigned char)*left;
        const unsigned char rightChar = (unsigned char)*right;
        if (tolower(leftChar) != tolower(rightChar)) return false;
        if (leftChar == '\0') return true;
        left++;
        right++;
    }
}

void updateWifiState(const CrsfCommandSnapshot &command) {
    if (!wifiCommand || wifiExitRequested) return;

    // Wi-Fi switches mode before some modules answer the final CONFIRMED or direct CLICK request. Once that
    // known transition times out, keep the command in its running state instead of presenting a retry.
    if (wifiActivationRequested && command.timedOut) {
        wifiModeActive = true;
        return;
    }

    // A confirmation response means the first CLICK did not start Wi-Fi yet.
    if (
        command.status == CRSF_COMMAND_ASK_CONFIRM &&
        !command.awaitingResponse
    ) {
        wifiActivationRequested = false;
        wifiModeActive = false;
        return;
    }

    if (
        command.status == CRSF_COMMAND_EXECUTING ||
        command.status == CRSF_COMMAND_CONFIRMED ||
        strstr(command.info, "WiFi Running") != nullptr
    ) {
        wifiModeActive = true;
    }
}

bool requestWifiExit(uint32_t nowMs) {
    if (!wifiModeActive || wifiExitRequested) return false;
    if (!CrsfCommandManager_request(parameterId, CRSF_COMMAND_CANCEL)) {
        return false;
    }
    wifiExitRequested = true;
    wifiModeActive = false;
    wifiExitRequestedMs = nowMs;
    requireRelease = true;
    return true;
}

void updateHold(uint32_t nowMs) {
    const bool held =
        InputManager_isMidPressed() ||
        UiManager_isCrsfCommandActionHeld();
    CrsfCommandSnapshot command;
    if (!getCommand(command)) return;
    updateWifiState(command);

    if (requireRelease) {
        holdStartedMs = 0;
        holdProgress = 0;
        if (!held) requireRelease = false;
        return;
    }

    const bool canRun = !command.awaitingResponse && (
        wifiModeActive || (
            !wifiExitRequested &&
            command.status != CRSF_COMMAND_EXECUTING &&
            command.status != CRSF_COMMAND_CONFIRMED
        )
    );
    if (!canRun || !held) {
        holdStartedMs = 0;
        holdProgress = 0;
        return;
    }

    if (holdStartedMs == 0) holdStartedMs = nowMs;
    const uint32_t heldMs = nowMs - holdStartedMs;
    holdProgress = heldMs >= COMMAND_HOLD_MS
        ? 100
        : (uint8_t)((heldMs * 100U) / COMMAND_HOLD_MS);
    if (heldMs < COMMAND_HOLD_MS) return;

    if (wifiModeActive) {
        requestWifiExit(nowMs);
        holdStartedMs = 0;
        holdProgress = 0;
        return;
    }

    const uint8_t step = command.status == CRSF_COMMAND_ASK_CONFIRM
        ? CRSF_COMMAND_CONFIRMED
        : CRSF_COMMAND_CLICK;
    CrsfParameterSnapshot parameter;
    const bool protect = CrsfDeviceManager_getParameter(
        parameterId,
        parameter
    ) && CrsfParameterPolicy_requiresTransportInhibit(
        parameter.type,
        parameter.name
    );
    if (protect) RuntimeSafety_setManagementInhibit(true);
    if (CrsfCommandManager_request(parameterId, step)) {
        commandStarted = true;
        commandProtected = commandProtected || protect;
        if (wifiCommand) wifiActivationRequested = true;
        requireRelease = true;
    } else if (protect && !commandProtected) {
        RuntimeSafety_setManagementInhibit(false);
    }
    holdStartedMs = 0;
    holdProgress = 0;
}

}  // namespace

void CrsfCommandMenu_begin(
    CrsfCommandMenu_NavigateFn navigateCallback,
    CrsfCommandMenu_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

void CrsfCommandMenu_open(uint8_t selectedParameterId) {
    parameterId = selectedParameterId;
    commandName[0] = '\0';
    commandStarted = false;
    requireRelease = InputManager_isMidPressed();
    wifiCommand = false;
    wifiActivationRequested = false;
    wifiModeActive = false;
    wifiExitRequested = false;
    wifiRescanStarted = false;
    commandProtected = false;
    RuntimeSafety_setManagementInhibit(false);
    holdStartedMs = 0;
    wifiExitRequestedMs = 0;
    holdProgress = 0;
    CrsfParameterSnapshot parameter;
    if (CrsfDeviceManager_getParameter(parameterId, parameter)) {
        strncpy(commandName, parameter.name, sizeof(commandName) - 1);
        commandName[sizeof(commandName) - 1] = '\0';
        wifiCommand = normalizedNameEquals(commandName, "Enable WiFi");
    }
    CrsfCommandManager_prepare(parameterId);
    navigate(SCREEN_CRSF_COMMAND);
}

void CrsfCommandMenu_render() {
    CrsfParameterSnapshot parameter;
    const bool haveParameter =
        CrsfDeviceManager_getParameter(parameterId, parameter);
    if (!haveParameter && commandName[0] == '\0') {
        UiManager_showPage(
            "ELRS COMMAND",
            "#FF6673 COMMAND UNAVAILABLE#\n#718099 USE BACK TO RETURN#"
        );
        return;
    }

    CrsfCommandSnapshot command;
    getCommand(command);
    updateWifiState(command);
    const char *state = "";
    const char *action = "HOLD 1.5S TO SEND";
    const char *detail = command.info[0] == '\0'
        ? (haveParameter ? parameter.valueText : "")
        : command.info;
    if (strcmp(detail, "READY") == 0) detail = "";
    bool danger = true;

    if (wifiExitRequested) {
        state = "EXITING WI-FI";
        detail = "RESTARTING ELRS MODULE";
        action = "PLEASE WAIT";
        danger = false;
    } else if (wifiModeActive) {
        state = "WI-FI MODE ACTIVE";
        detail = "10.0.0.1  |  elrs_tx.local";
        action = "HOLD 1.5S TO EXIT WI-FI";
    } else if (requireRelease) {
        state = "RELEASE CONTROL";
        action = "RELEASE TO ARM";
    } else if (command.awaitingResponse) {
        state = "WAITING FOR MODULE";
        action = "COMMAND SENT";
        danger = false;
    } else if (command.timedOut) {
        state = "NO RESPONSE";
        action = "HOLD 1.5S TO RETRY";
    } else if (command.status == CRSF_COMMAND_ASK_CONFIRM) {
        state = "CONFIRM REQUIRED";
        action = "HOLD 1.5S TO CONFIRM";
    } else if (
        command.status == CRSF_COMMAND_EXECUTING ||
        command.status == CRSF_COMMAND_CONFIRMED
    ) {
        state = "EXECUTING";
        action = "WAITING FOR MODULE";
        danger = false;
    } else if (command.status == CRSF_COMMAND_CANCEL) {
        state = "CANCELLED";
        action = "HOLD 1.5S TO SEND AGAIN";
    } else if (commandStarted) {
        state = "COMPLETE";
        action = "HOLD 1.5S TO SEND AGAIN";
        danger = false;
    }

    UiManager_showCrsfCommand(
        commandName[0] == '\0' && haveParameter
            ? parameter.name
            : commandName,
        state,
        detail,
        action,
        holdProgress,
        danger
    );
}

void CrsfCommandMenu_handleBack() {
    CrsfCommandSnapshot command;
    if (getCommand(command)) updateWifiState(command);
    if (wifiExitRequested) return;
    if (commandProtected && command.active && command.awaitingResponse) {
        UiManager_showRuntimeToast("ELRS COMMAND", "WAIT FOR MODULE RESPONSE");
        return;
    }
    if (wifiModeActive) {
        requestWifiExit(millis());
        redraw();
        return;
    }
    if (
        command.active &&
        command.status == CRSF_COMMAND_ASK_CONFIRM &&
        !command.awaitingResponse
    ) {
        CrsfCommandManager_request(parameterId, CRSF_COMMAND_CANCEL);
    }
    if (commandProtected) {
        releaseProtectedCommand(false);
    }
    navigate(SCREEN_CRSF_PARAMETERS);
}

void CrsfCommandMenu_handleInput(bool left) {
    if (left) CrsfCommandMenu_handleBack();
}

void CrsfCommandMenu_update() {
    const uint32_t nowMs = millis();
    if (nowMs - lastRefreshMs < 50) return;
    lastRefreshMs = nowMs;

    // The command view is modal, so its own Cancel control must be handled before hold progress. This mirrors
    // hardware Back without allowing a release over the underlying parameter list to activate another row.
    if (UiManager_consumeCrsfCommandCancelRequest()) {
        CrsfCommandMenu_handleBack();
        return;
    }

    if (
        wifiExitRequested &&
        !wifiRescanStarted &&
        nowMs - wifiExitRequestedMs >= WIFI_EXIT_RESCAN_DELAY_MS
    ) {
        wifiRescanStarted = true;
        CrsfDeviceManager_requestScan();
        if (commandProtected) {
            releaseProtectedCommand(true);
        }
        navigate(SCREEN_CRSF_DEVICES);
        return;
    }

    updateHold(nowMs);
    CrsfCommandSnapshot command;
    if (commandProtected && getCommand(command)) {
        updateWifiState(command);
        const bool complete = !wifiModeActive && !wifiExitRequested &&
            !command.awaitingResponse &&
            command.status != CRSF_COMMAND_ASK_CONFIRM &&
            command.status != CRSF_COMMAND_EXECUTING &&
            command.status != CRSF_COMMAND_CONFIRMED;
        if (complete && commandStarted) {
            releaseProtectedCommand(true);
        }
    }
    redraw();
}
