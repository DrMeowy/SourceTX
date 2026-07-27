#include "CrsfCommandMenu.h"

#include <ctype.h>
#include <string.h>

#include "CrsfCommandManager.h"
#include "CrsfDeviceManager.h"
#include "InputManager.h"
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
uint32_t holdStartedMs = 0;
uint32_t wifiExitRequestedMs = 0;
uint8_t holdProgress = 0;
uint32_t lastRefreshMs = 0;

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

    // Wi-Fi switches mode before some modules answer the final CONFIRMED or
    // direct CLICK request. Once that known transition times out, keep the
    // command in its running state instead of presenting a retry.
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
    if (CrsfCommandManager_request(parameterId, step)) {
        commandStarted = true;
        if (wifiCommand) wifiActivationRequested = true;
        requireRelease = true;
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
    requireRelease = true;
    wifiCommand = false;
    wifiActivationRequested = false;
    wifiModeActive = false;
    wifiExitRequested = false;
    wifiRescanStarted = false;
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
    const char *state = "READY";
    const char *action = "HOLD MID 1.5S";
    const char *detail = command.info[0] == '\0'
        ? (haveParameter ? parameter.valueText : "")
        : command.info;
    bool danger = true;

    if (wifiExitRequested) {
        state = "EXITING WI-FI";
        detail = "RESTARTING ELRS MODULE";
        action = "PLEASE WAIT";
        danger = false;
    } else if (wifiModeActive) {
        state = "WI-FI MODE ACTIVE";
        detail = "10.0.0.1  |  elrs_tx.local";
        action = "HOLD TO EXIT WI-FI";
    } else if (requireRelease) {
        state = "RELEASE MID";
        action = "RELEASE TO ARM";
    } else if (command.awaitingResponse) {
        state = "WAITING FOR MODULE";
        action = "COMMAND SENT";
        danger = false;
    } else if (command.timedOut) {
        state = "NO RESPONSE";
        action = "HOLD TO RETRY";
    } else if (command.status == CRSF_COMMAND_ASK_CONFIRM) {
        state = "CONFIRM REQUIRED";
        action = "HOLD TO CONFIRM";
    } else if (
        command.status == CRSF_COMMAND_EXECUTING ||
        command.status == CRSF_COMMAND_CONFIRMED
    ) {
        state = "EXECUTING";
        action = "WAITING FOR MODULE";
        danger = false;
    } else if (command.status == CRSF_COMMAND_CANCEL) {
        state = "CANCELLED";
        action = "HOLD TO RUN AGAIN";
    } else if (commandStarted) {
        state = "COMMAND COMPLETE";
        action = "HOLD TO RUN AGAIN";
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
    navigate(SCREEN_CRSF_PARAMETERS);
}

void CrsfCommandMenu_handleInput(bool left) {
    if (left) CrsfCommandMenu_handleBack();
}

void CrsfCommandMenu_update() {
    const uint32_t nowMs = millis();
    if (nowMs - lastRefreshMs < 50) return;
    lastRefreshMs = nowMs;

    if (
        wifiExitRequested &&
        !wifiRescanStarted &&
        nowMs - wifiExitRequestedMs >= WIFI_EXIT_RESCAN_DELAY_MS
    ) {
        wifiRescanStarted = true;
        CrsfDeviceManager_requestScan();
        navigate(SCREEN_CRSF_DEVICES);
        return;
    }

    updateHold(nowMs);
    redraw();
}
