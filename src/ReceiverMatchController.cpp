#include "ReceiverMatchController.h"

#include <string.h>

#include "Config.h"
#include "Debug.h"
#include "Backlight.h"
#include "ModelManager.h"
#include "ReceiverMatchView.h"
#include "ReceiverProfileBindingStore.h"
#include "RuntimeSafety.h"
#include "SharedState.h"
#include "StartupPreflight.h"
#include "UiGlobalActions.h"
#include "UiManager.h"

namespace {

constexpr uint32_t LINK_STABLE_MS = 700;
constexpr uint32_t IDENTITY_TIMEOUT_MS = 3600;
constexpr uint32_t READY_REPROBE_MS = 10000;

ReceiverMatchSnapshot match;
ReceiverMatch_ActivateModelFn activateModelFn = nullptr;
ReceiverMatch_OpenFlowFn openCreateModelFn = nullptr;
ReceiverMatch_OpenFlowFn openAssignExistingFn = nullptr;
ReceiverMatch_ReturnFn returnToDashboardFn = nullptr;
uint32_t linkStableSinceMs = 0;
uint32_t identityWaitStartedMs = 0;
uint32_t nextReadyProbeMs = 0;
uint32_t readyProbeStartedMs = 0;
uint32_t confirmedSerial = 0;
uint32_t confirmedHardwareId = 0;
uint8_t confirmedModelMatchId = RECEIVER_MODEL_MATCH_DISABLED;
bool confirmedUsesModelMatch = false;
bool readyProbeActive = false;
bool initialized = false;
bool autoModelMatchEnabled = false;

void showStateDecision();

void setInhibited(bool inhibited) {
    match.outputInhibited = inhibited;
    RuntimeSafety_setReceiverMatchInhibit(inhibited);
}

bool linkIsOnline() {
    TelemetryState telemetry;
    return SharedState_getTelemetry(telemetry, 0) && telemetry.online &&
        telemetry.lq > 0;
}

const char *receiverName() {
    return match.identity.deviceName[0] != '\0'
        ? match.identity.deviceName
        : "CRSF RECEIVER";
}

void shortSerial(char *out, size_t outSize) {
    if (out == nullptr || outSize == 0) return;
    if (match.identity.modelMatchValid) {
        snprintf(
            out,
            outSize,
            "MM-%u",
            (unsigned)match.identity.modelMatchId
        );
        return;
    }
    if (match.modelMatch.supported && match.modelMatch.receiverIdValid) {
        snprintf(out, outSize, "MM-UNSET");
        return;
    }
    snprintf(
        out,
        outSize,
        "%08lX",
        (unsigned long)match.identity.serialNumber
    );
}

bool loadModelName(uint8_t modelIndex, char *out, size_t outSize) {
    if (out == nullptr || outSize == 0) return false;
    ModelConfig model;
    if (modelIndex < 1 || modelIndex > ModelManager_getModelCount()) {
        out[0] = '\0';
        return false;
    }
    ModelManager_loadModelFromStorage(modelIndex, model);
    snprintf(out, outSize, "%s", model.name);
    return true;
}

void hideDecision() {
    UiManager_hideReceiverMatch();
}

void showKnownReceiver() {
    char modelName[sizeof(ModelConfig::name)];
    if (!loadModelName(
            match.suggestedModelIndex, modelName, sizeof(modelName))) {
        match.state = RECEIVER_MATCH_IDENTITY_CONFLICT;
        showStateDecision();
        return;
    }
    char message[128];
    snprintf(
        message,
        sizeof(message),
        "%s\nPROFILE: %s\n\nLOAD THIS MODEL?",
        receiverName(),
        modelName
    );
    const ReceiverMatchViewButton buttons[] = {
        {"LOAD MODEL", UI_RECEIVER_MATCH_LOAD_MODEL, true, false},
        {"KEEP LOCKED", UI_RECEIVER_MATCH_KEEP_LOCKED, false, false}
    };
    UiManager_showReceiverMatch(
        "RECEIVER FOUND", message, buttons, 2);
    Backlight_keepAwake();
}

void showUnknownReceiver() {
    char serial[12];
    shortSerial(serial, sizeof(serial));
    char message[112];
    snprintf(
        message,
        sizeof(message),
        "%s\nID: %s\n\nWHAT WOULD YOU LIKE TO DO?",
        receiverName(),
        serial
    );
    const ReceiverMatchViewButton buttons[] = {
        {"CREATE MODEL", UI_RECEIVER_MATCH_CREATE_MODEL, true, false},
        {"ASSIGN EXISTING", UI_RECEIVER_MATCH_ASSIGN_EXISTING, false, false},
        {"CANCEL", UI_RECEIVER_MATCH_CANCEL, false, true}
    };
    UiManager_showReceiverMatch(
        "NEW RECEIVER FOUND", message, buttons, 3);
    Backlight_keepAwake();
}

void showNoIdentity(const char *title, const char *detail) {
    const ReceiverMatchViewButton buttons[] = {
        {"CHOOSE MODEL", UI_RECEIVER_MATCH_CHOOSE_MODEL, true, false},
        {"KEEP LOCKED", UI_RECEIVER_MATCH_KEEP_LOCKED, false, false}
    };
    UiManager_showReceiverMatch(title, detail, buttons, 2);
    Backlight_keepAwake();
}

void showReassignConfirmation() {
    char modelName[sizeof(ModelConfig::name)];
    loadModelName(match.pendingModelIndex, modelName, sizeof(modelName));
    char message[144];
    snprintf(
        message,
        sizeof(message),
        "%s IS ALREADY BOUND TO ANOTHER RECEIVER.\n\nREPLACE ITS RECEIVER BINDING?",
        modelName
    );
    const ReceiverMatchViewButton buttons[] = {
        {"REPLACE", UI_RECEIVER_MATCH_REPLACE_BINDING, false, true},
        {"CANCEL", UI_RECEIVER_MATCH_CANCEL, false, false}
    };
    UiManager_showReceiverMatch(
        "REASSIGN RECEIVER?", message, buttons, 2);
    Backlight_keepAwake();
}

void showManualConfirmation() {
    char modelName[sizeof(ModelConfig::name)];
    loadModelName(match.pendingModelIndex, modelName, sizeof(modelName));
    char message[144];
    snprintf(
        message,
        sizeof(message),
        "RECEIVER IDENTITY IS NOT BOUND TO\n%s.\n\nUSE THIS MODEL FOR THIS SESSION?",
        modelName
    );
    const ReceiverMatchViewButton buttons[] = {
        {"USE MODEL", UI_RECEIVER_MATCH_USE_MANUAL, true, false},
        {"KEEP LOCKED", UI_RECEIVER_MATCH_KEEP_LOCKED, false, false}
    };
    UiManager_showReceiverMatch(
        "UNVERIFIED MODEL", message, buttons, 2);
    Backlight_keepAwake();
}

void showModelMatchConfiguring(const char *detail) {
    const ReceiverMatchViewButton buttons[] = {
        {"KEEP LOCKED", UI_RECEIVER_MATCH_KEEP_LOCKED, false, false}
    };
    UiManager_showReceiverMatch(
        "SETTING RECEIVER ID",
        detail == nullptr
            ? "CONFIGURING MODEL MATCH...\nOUTPUTS REMAIN LOCKED."
            : detail,
        buttons,
        1
    );
    Backlight_keepAwake();
}

void showStateDecision() {
    switch (match.state) {
        case RECEIVER_MATCH_KNOWN_CONFIRMATION:
            showKnownReceiver();
            break;
        case RECEIVER_MATCH_UNKNOWN_ACTION:
            showUnknownReceiver();
            break;
        case RECEIVER_MATCH_NO_IDENTITY:
            showNoIdentity(
                "RECEIVER ID UNAVAILABLE",
                match.identity.unsupported
                    ? "NO PHYSICAL SERIAL WAS PROVIDED.\nMODEL MATCH IS UNAVAILABLE; SELECT A MODEL MANUALLY OR KEEP OUTPUTS LOCKED."
                    : "THE ONLINE RECEIVER DID NOT PROVIDE A FRESH SERIAL.\nSELECT A MODEL MANUALLY OR KEEP OUTPUTS LOCKED."
            );
            break;
        case RECEIVER_MATCH_MULTIPLE_RECEIVERS:
            showNoIdentity(
                "MULTIPLE RECEIVERS FOUND",
                "POWER OFF THE EXTRA RECEIVER, THEN RECONNECT.\nAUTOMATIC MODEL SELECTION IS LOCKED."
            );
            break;
        case RECEIVER_MATCH_STALE_IDENTITY:
            showNoIdentity(
                "RECEIVER ID EXPIRED",
                "A FRESH RECEIVER ID COULD NOT BE VERIFIED.\nOUTPUTS REMAIN LOCKED."
            );
            break;
        case RECEIVER_MATCH_IDENTITY_CONFLICT:
            showNoIdentity(
                "RECEIVER ID CONFLICT",
                "THE SERIAL MATCHES A SAVED RECEIVER BUT ITS HARDWARE ID CHANGED.\nAUTOMATIC LOADING IS DISABLED."
            );
            break;
        case RECEIVER_MATCH_REASSIGN_CONFIRMATION:
            showReassignConfirmation();
            break;
        case RECEIVER_MATCH_MANUAL_CONFIRMATION:
            showManualConfirmation();
            break;
        case RECEIVER_MATCH_MODEL_MATCH_CONFIGURING:
            showModelMatchConfiguring(
                "ASSIGNING A UNIQUE MODEL MATCH ID...\nOUTPUTS REMAIN LOCKED."
            );
            break;
        case RECEIVER_MATCH_MODEL_MATCH_VERIFYING:
            showModelMatchConfiguring(
                "VERIFYING THE RECEIVER MODEL ID...\nOUTPUTS REMAIN LOCKED."
            );
            break;
        default:
            break;
    }
}

void enterState(ReceiverMatchState state, bool present = true) {
    match.state = state;
    if (present) showStateDecision();
}

bool identityStillCurrent() {
    return match.linkOnline &&
        ((match.identity.valid && match.identity.fresh &&
          match.identity.serialNumber != 0) ||
         match.identity.modelMatchValid);
}

bool usingModelMatchIdentity() {
    return match.identity.modelMatchValid &&
        (!match.identity.valid || match.identity.serialNumber == 0);
}

bool modelMatchAvailable() {
    return match.modelMatch.supported &&
        match.modelMatch.receiverIdValid &&
        (!match.identity.valid || match.identity.serialNumber == 0);
}

void evaluateIdentity() {
    if (match.identity.multipleReceivers) {
        setInhibited(true);
        enterState(RECEIVER_MATCH_MULTIPLE_RECEIVERS);
        return;
    }
    if (!identityStillCurrent()) return;

    if (usingModelMatchIdentity()) {
        ReceiverModelBinding binding;
        const ReceiverBindingLookup lookup =
            ReceiverProfileBindingStore_findModelMatch(
                match.identity.modelMatchId,
                binding
            );
        if (lookup == RECEIVER_BINDING_FOUND) {
            match.suggestedModelIndex = binding.modelIndex;
            setInhibited(true);
            enterState(RECEIVER_MATCH_KNOWN_CONFIRMATION);
            return;
        }
        match.suggestedModelIndex = 0;
        setInhibited(true);
        enterState(RECEIVER_MATCH_UNKNOWN_ACTION);
        return;
    }

    ReceiverModelBinding binding;
    const ReceiverBindingLookup lookup =
        ReceiverProfileBindingStore_findReceiver(
            match.identity.serialNumber,
            match.identity.hardwareId,
            binding
        );
    if (lookup == RECEIVER_BINDING_HARDWARE_CONFLICT) {
        setInhibited(true);
        enterState(RECEIVER_MATCH_IDENTITY_CONFLICT);
        return;
    }
    if (lookup == RECEIVER_BINDING_FOUND) {
        match.suggestedModelIndex = binding.modelIndex;
        setInhibited(true);
        enterState(RECEIVER_MATCH_KNOWN_CONFIRMATION);
        return;
    }
    match.suggestedModelIndex = 0;
    setInhibited(true);
    enterState(RECEIVER_MATCH_UNKNOWN_ACTION);
}

bool finalizeActivation(uint8_t modelIndex) {
    setInhibited(true);
    if (activateModelFn == nullptr || !activateModelFn(modelIndex)) {
        enterState(RECEIVER_MATCH_IDENTITY_CONFLICT);
        return false;
    }
    match.pendingModelIndex = modelIndex;
    confirmedSerial = match.identity.serialNumber;
    confirmedHardwareId = match.identity.hardwareId;
    confirmedModelMatchId = match.identity.modelMatchValid
        ? match.identity.modelMatchId
        : RECEIVER_MODEL_MATCH_DISABLED;
    confirmedUsesModelMatch = usingModelMatchIdentity();
    match.state = RECEIVER_MATCH_MODEL_SELECTED;
    StartupPreflight_requireRecheck();
    match.state = RECEIVER_MATCH_PREFLIGHT_REQUIRED;
    hideDecision();
    if (returnToDashboardFn != nullptr) returnToDashboardFn();
    return true;
}

bool activateAndRequirePreflight(uint8_t modelIndex) {
    if (usingModelMatchIdentity()) {
        if (!ReceiverModelMatchManager_requestVerify(
                match.identity.modelMatchId)) {
            enterState(RECEIVER_MATCH_IDENTITY_CONFLICT);
            return false;
        }
        match.pendingModelIndex = modelIndex;
        setInhibited(true);
        match.state = RECEIVER_MATCH_MODEL_MATCH_VERIFYING;
        hideDecision();
        showStateDecision();
        return true;
    }
    return finalizeActivation(modelIndex);
}

bool bindAndActivate(uint8_t modelIndex, bool replaceExisting) {
    if (!identityStillCurrent() && !modelMatchAvailable()) {
        enterState(RECEIVER_MATCH_STALE_IDENTITY);
        return false;
    }
    if (modelMatchAvailable()) {
        uint8_t modelMatchId = RECEIVER_MODEL_MATCH_DISABLED;
        ReceiverModelBinding existing;
        if (ReceiverProfileBindingStore_findModel(modelIndex, existing)) {
            if (
                existing.identityType != RECEIVER_BINDING_ID_MODEL_MATCH &&
                !replaceExisting
            ) return false;
            if (
                existing.identityType == RECEIVER_BINDING_ID_MODEL_MATCH &&
                existing.modelMatchId != match.identity.modelMatchId &&
                !replaceExisting
            ) return false;
        }
        if (ReceiverProfileBindingStore_findModelMatch(
                match.identity.modelMatchId, existing) ==
            RECEIVER_BINDING_FOUND &&
            existing.modelIndex != modelIndex) {
            return false;
        }
        if (replaceExisting && match.identity.modelMatchValid) {
            modelMatchId = match.identity.modelMatchId;
        } else if (!ReceiverProfileBindingStore_nextModelMatchId(modelMatchId)) {
            enterState(RECEIVER_MATCH_IDENTITY_CONFLICT);
            return false;
        }
        if (!ReceiverModelMatchManager_requestConfigure(modelMatchId)) {
            enterState(RECEIVER_MATCH_IDENTITY_CONFLICT);
            return false;
        }
        match.pendingModelIndex = modelIndex;
        match.identity.modelMatchId = modelMatchId;
        match.identity.modelMatchValid = false;
        setInhibited(true);
        match.state = RECEIVER_MATCH_MODEL_MATCH_CONFIGURING;
        hideDecision();
        showStateDecision();
        return true;
    }
    if (!ReceiverProfileBindingStore_assign(
            match.identity.serialNumber,
            match.identity.hardwareId,
            modelIndex,
            replaceExisting)) {
        enterState(RECEIVER_MATCH_IDENTITY_CONFLICT);
        return false;
    }
    return activateAndRequirePreflight(modelIndex);
}

void restartForLinkLoss() {
    setInhibited(true);
    hideDecision();
    ReceiverIdentityManager_cancelProbe();
    ReceiverModelMatchManager_cancel();
    match.identity = ReceiverIdentitySnapshot();
    match.suggestedModelIndex = 0;
    match.pendingModelIndex = 0;
    match.state = RECEIVER_MATCH_WAITING_FOR_LINK;
    linkStableSinceMs = 0;
    identityWaitStartedMs = 0;
    readyProbeActive = false;
    readyProbeStartedMs = 0;
    confirmedSerial = 0;
    confirmedHardwareId = 0;
    confirmedModelMatchId = RECEIVER_MODEL_MATCH_DISABLED;
    confirmedUsesModelMatch = false;
    DEBUG_PRINTLN("[RXMATCH] Link lost; transport output locked");
}

}  // namespace

bool ReceiverMatchController_begin() {
    if (initialized) return true;
    initialized = true;
    match = ReceiverMatchSnapshot();
    TransmitterSettings settings;
    if (ModelManager_loadTransmitterSettings(settings)) {
        autoModelMatchEnabled = settings.experimentalAutoModelMatch;
    } else {
        // Missing or corrupt settings leave automatic switching disabled.
        autoModelMatchEnabled = false;
    }
    setInhibited(autoModelMatchEnabled);
    const bool identityReady = ReceiverIdentityManager_begin();
    const bool modelMatchReady = ReceiverModelMatchManager_begin();
    const bool storageReady = ReceiverProfileBindingStore_begin();
    DEBUG_PRINTF(
        "[SYSTEM] Receiver match controller ready; auto model match %s\n",
        autoModelMatchEnabled ? "ENABLED" : "DISABLED"
    );
    return identityReady && modelMatchReady && storageReady;
}

void ReceiverMatchController_setEnabled(bool enabled) {
    if (!initialized) ReceiverMatchController_begin();
    if (autoModelMatchEnabled == enabled) return;
    autoModelMatchEnabled = enabled;
    ReceiverIdentityManager_cancelProbe();
    ReceiverModelMatchManager_cancel();
    UiManager_hideReceiverMatch();
    match = ReceiverMatchSnapshot();
    setInhibited(enabled);
    DEBUG_PRINTF(
        "[RXMATCH] Experimental automatic matching %s\n",
        enabled ? "enabled" : "disabled"
    );
}

bool ReceiverMatchController_isEnabled() {
    return autoModelMatchEnabled;
}

void ReceiverMatchController_setUiCallbacks(
    ReceiverMatch_ActivateModelFn activateModel,
    ReceiverMatch_OpenFlowFn openCreateModel,
    ReceiverMatch_OpenFlowFn openAssignExisting,
    ReceiverMatch_ReturnFn returnToDashboard
) {
    activateModelFn = activateModel;
    openCreateModelFn = openCreateModel;
    openAssignExistingFn = openAssignExisting;
    returnToDashboardFn = returnToDashboard;
}

void ReceiverMatchController_update() {
    if (!initialized) ReceiverMatchController_begin();
    if (!autoModelMatchEnabled) {
        // Manual mode does not probe or hold the receiver-match gate.
        if (UiManager_isReceiverMatchVisible()) UiManager_hideReceiverMatch();
        // Clear both the transport gate and cached snapshot.
        setInhibited(false);
        match.linkOnline = linkIsOnline();
        match.state = RECEIVER_MATCH_WAITING_FOR_LINK;
        return;
    }
    const uint32_t now = millis();
    const bool online = linkIsOnline();
    match.linkOnline = online;
    ReceiverIdentityManager_update(online);
    ReceiverIdentityManager_snapshot(match.identity);

    ReceiverModelMatchSnapshot modelMatch;
    ReceiverModelMatchManager_snapshot(modelMatch);
    if (
        online && match.identity.unsupported &&
        (match.state == RECEIVER_MATCH_WAITING_FOR_IDENTITY ||
         match.state == RECEIVER_MATCH_READY) &&
        !modelMatch.active
    ) {
        ReceiverModelMatchManager_startProbe();
    }
    ReceiverModelMatchManager_update(online);
    ReceiverModelMatchManager_snapshot(modelMatch);
    match.modelMatch = modelMatch;
    if (modelMatch.receiverIdValid &&
        modelMatch.receiverId != RECEIVER_MODEL_MATCH_DISABLED) {
        match.identity.modelMatchValid = true;
        match.identity.modelMatchId = modelMatch.receiverId;
    } else {
        match.identity.modelMatchValid = false;
        match.identity.modelMatchId = RECEIVER_MODEL_MATCH_DISABLED;
    }

    if (!online) {
        if (match.state != RECEIVER_MATCH_WAITING_FOR_LINK) restartForLinkLoss();
        return;
    }

    if (match.state == RECEIVER_MATCH_WAITING_FOR_LINK) {
        if (linkStableSinceMs == 0) linkStableSinceMs = now;
        if (now - linkStableSinceMs < LINK_STABLE_MS) return;
        match.state = RECEIVER_MATCH_LINK_STABLE;
        ReceiverIdentityManager_startProbe();
        identityWaitStartedMs = now;
        match.state = RECEIVER_MATCH_PROBE_REQUESTED;
        match.state = RECEIVER_MATCH_WAITING_FOR_IDENTITY;
        return;
    }

    if (match.state == RECEIVER_MATCH_WAITING_FOR_IDENTITY) {
        if (modelMatch.supported && modelMatch.receiverIdValid &&
            modelMatch.receiverId != RECEIVER_MODEL_MATCH_DISABLED) {
            evaluateIdentity();
            return;
        }
        if (modelMatch.supported && modelMatch.receiverIdValid &&
            modelMatch.receiverId == RECEIVER_MODEL_MATCH_DISABLED) {
            match.suggestedModelIndex = 0;
            setInhibited(true);
            enterState(RECEIVER_MATCH_UNKNOWN_ACTION);
            return;
        }
        if (match.identity.multipleReceivers || match.identity.valid) {
            evaluateIdentity();
            return;
        }
        if (now - identityWaitStartedMs >= IDENTITY_TIMEOUT_MS) {
            setInhibited(true);
            enterState(
                match.identity.unsupported && !modelMatch.operationFailed
                    ? RECEIVER_MATCH_NO_IDENTITY
                    : RECEIVER_MATCH_STALE_IDENTITY
            );
        }
        return;
    }

    if (
        match.state == RECEIVER_MATCH_MODEL_MATCH_CONFIGURING ||
        match.state == RECEIVER_MATCH_MODEL_MATCH_VERIFYING
    ) {
        if (modelMatch.operationFailed) {
            setInhibited(true);
            enterState(RECEIVER_MATCH_IDENTITY_CONFLICT);
            return;
        }
        if (modelMatch.operationSucceeded) {
            if (match.state == RECEIVER_MATCH_MODEL_MATCH_CONFIGURING) {
                match.identity.modelMatchId = modelMatch.targetId;
                match.identity.modelMatchValid = true;
                if (!ReceiverProfileBindingStore_assignModelMatch(
                        modelMatch.targetId,
                        match.pendingModelIndex,
                        false
                    )) {
                    enterState(RECEIVER_MATCH_IDENTITY_CONFLICT);
                    return;
                }
            }
            match.identity.modelMatchValid = true;
            match.identity.modelMatchId = modelMatch.targetId;
            ReceiverModelMatchManager_cancel();
            finalizeActivation(match.pendingModelIndex);
        }
        return;
    }

    if (match.state == RECEIVER_MATCH_PREFLIGHT_REQUIRED) {
        if (StartupPreflight_isAccepted()) {
            setInhibited(false);
            match.state = RECEIVER_MATCH_READY;
            nextReadyProbeMs = now + READY_REPROBE_MS;
            DEBUG_PRINTF(
                "[RXMATCH] Model %u verified; CRSF output released\n",
                match.pendingModelIndex
            );
        }
        return;
    }

    if (match.state == RECEIVER_MATCH_READY) {
        if (
            confirmedUsesModelMatch &&
            !modelMatch.active
        ) {
            ReceiverModelMatchManager_startProbe();
            return;
        }
        if (!readyProbeActive && (int32_t)(now - nextReadyProbeMs) >= 0) {
            if (confirmedUsesModelMatch) {
                ReceiverModelMatchManager_startProbe();
            } else {
                ReceiverIdentityManager_startProbe();
            }
            readyProbeActive = true;
            readyProbeStartedMs = now;
        }
        if (readyProbeActive) {
            ReceiverModelMatchManager_snapshot(modelMatch);
            if (confirmedUsesModelMatch && modelMatch.receiverIdValid) {
                readyProbeActive = false;
                readyProbeStartedMs = 0;
                nextReadyProbeMs = now + READY_REPROBE_MS;
                if (modelMatch.receiverId != confirmedModelMatchId) {
                    setInhibited(true);
                    enterState(RECEIVER_MATCH_IDENTITY_CONFLICT);
                }
            } else if (
                confirmedUsesModelMatch &&
                now - readyProbeStartedMs >= IDENTITY_TIMEOUT_MS
            ) {
                ReceiverModelMatchManager_cancel();
                readyProbeActive = false;
                readyProbeStartedMs = 0;
                nextReadyProbeMs = now + READY_REPROBE_MS;
            } else if (match.identity.multipleReceivers) {
                readyProbeActive = false;
                setInhibited(true);
                enterState(RECEIVER_MATCH_MULTIPLE_RECEIVERS);
            } else if (match.identity.valid) {
                readyProbeActive = false;
                readyProbeStartedMs = 0;
                nextReadyProbeMs = now + READY_REPROBE_MS;
                if (
                    match.identity.serialNumber != confirmedSerial ||
                    (confirmedHardwareId != 0 && match.identity.hardwareId != 0 &&
                     match.identity.hardwareId != confirmedHardwareId)
                ) {
                    setInhibited(true);
                    evaluateIdentity();
                }
            } else if (now - readyProbeStartedMs >= IDENTITY_TIMEOUT_MS) {
                // Retry missed background probes without disturbing a confirmed link.
                ReceiverIdentityManager_cancelProbe();
                readyProbeActive = false;
                readyProbeStartedMs = 0;
                nextReadyProbeMs = now + READY_REPROBE_MS;
            }
        }
    }
}

bool ReceiverMatchController_handleAction(int action) {
    if (!initialized) return false;
    switch (action) {
        case UI_RECEIVER_MATCH_LOAD_MODEL:
            if (match.state != RECEIVER_MATCH_KNOWN_CONFIRMATION) return false;
            return activateAndRequirePreflight(match.suggestedModelIndex);

        case UI_RECEIVER_MATCH_KEEP_LOCKED:
        case UI_RECEIVER_MATCH_CANCEL:
            ReceiverModelMatchManager_cancel();
            setInhibited(true);
            hideDecision();
            match.state = RECEIVER_MATCH_USER_CANCELLED;
            if (returnToDashboardFn != nullptr) returnToDashboardFn();
            return true;

        case UI_RECEIVER_MATCH_CREATE_MODEL:
            if (match.state != RECEIVER_MATCH_UNKNOWN_ACTION) return false;
            hideDecision();
            match.state = RECEIVER_MATCH_CREATE_MODEL;
            if (openCreateModelFn != nullptr) openCreateModelFn();
            return true;

        case UI_RECEIVER_MATCH_ASSIGN_EXISTING:
            if (match.state != RECEIVER_MATCH_UNKNOWN_ACTION) return false;
            hideDecision();
            match.state = RECEIVER_MATCH_ASSIGN_EXISTING;
            if (openAssignExistingFn != nullptr) openAssignExistingFn();
            return true;

        case UI_RECEIVER_MATCH_CHOOSE_MODEL:
            if (
                match.state != RECEIVER_MATCH_NO_IDENTITY &&
                match.state != RECEIVER_MATCH_MULTIPLE_RECEIVERS &&
                match.state != RECEIVER_MATCH_STALE_IDENTITY &&
                match.state != RECEIVER_MATCH_IDENTITY_CONFLICT
            ) return false;
            hideDecision();
            match.state = RECEIVER_MATCH_ASSIGN_EXISTING;
            if (openAssignExistingFn != nullptr) openAssignExistingFn();
            return true;

        case UI_RECEIVER_MATCH_REPLACE_BINDING:
            if (match.state != RECEIVER_MATCH_REASSIGN_CONFIRMATION) {
                return false;
            }
            return bindAndActivate(match.pendingModelIndex, true);

        case UI_RECEIVER_MATCH_USE_MANUAL:
            if (match.state != RECEIVER_MATCH_MANUAL_CONFIRMATION) return false;
            return activateAndRequirePreflight(match.pendingModelIndex);

        default:
            return false;
    }
}

bool ReceiverMatchController_handleNavigation(bool left, bool mid) {
    if (!ReceiverMatchController_isDecisionVisible()) return false;
    if (left) return ReceiverMatchController_handleAction(
        UI_RECEIVER_MATCH_KEEP_LOCKED);
    if (!mid) return true;
    switch (match.state) {
        case RECEIVER_MATCH_KNOWN_CONFIRMATION:
            return ReceiverMatchController_handleAction(
                UI_RECEIVER_MATCH_LOAD_MODEL);
        case RECEIVER_MATCH_UNKNOWN_ACTION:
            return ReceiverMatchController_handleAction(
                UI_RECEIVER_MATCH_CREATE_MODEL);
        case RECEIVER_MATCH_REASSIGN_CONFIRMATION:
            return ReceiverMatchController_handleAction(
                UI_RECEIVER_MATCH_REPLACE_BINDING);
        case RECEIVER_MATCH_MANUAL_CONFIRMATION:
            return ReceiverMatchController_handleAction(
                UI_RECEIVER_MATCH_USE_MANUAL);
        default:
            return true;
    }
}

bool ReceiverMatchController_isDecisionVisible() {
    return autoModelMatchEnabled && UiManager_isReceiverMatchVisible();
}

bool ReceiverMatchController_isOutputInhibited() {
    return autoModelMatchEnabled && match.outputInhibited;
}

ReceiverMatchSnapshot ReceiverMatchController_snapshot() {
    return match;
}

void ReceiverMatchController_modelAssignmentSelected(uint8_t modelIndex) {
    if (match.state != RECEIVER_MATCH_ASSIGN_EXISTING) return;
    if (modelIndex == 0) {
        setInhibited(true);
        match.state = RECEIVER_MATCH_USER_CANCELLED;
        if (returnToDashboardFn != nullptr) returnToDashboardFn();
        return;
    }
    if (!identityStillCurrent()) {
        match.pendingModelIndex = modelIndex;
        enterState(RECEIVER_MATCH_MANUAL_CONFIRMATION);
        return;
    }

    ReceiverModelBinding existing;
    if (ReceiverProfileBindingStore_findModel(modelIndex, existing)) {
        const bool sameSerial =
            existing.identityType == RECEIVER_BINDING_ID_SERIAL &&
            existing.receiverSerial == match.identity.serialNumber;
        const bool sameModelMatch =
            existing.identityType == RECEIVER_BINDING_ID_MODEL_MATCH &&
            usingModelMatchIdentity() &&
            existing.modelMatchId == match.identity.modelMatchId;
        if (!sameSerial && !sameModelMatch) {
            match.pendingModelIndex = modelIndex;
            enterState(RECEIVER_MATCH_REASSIGN_CONFIRMATION);
            return;
        }
    }
    bindAndActivate(modelIndex, false);
}

void ReceiverMatchController_modelCreationCompleted(
    uint8_t modelIndex,
    bool success
) {
    if (match.state != RECEIVER_MATCH_CREATE_MODEL) return;
    if (!success || modelIndex == 0) {
        setInhibited(true);
        hideDecision();
        match.state = RECEIVER_MATCH_USER_CANCELLED;
        if (returnToDashboardFn != nullptr) returnToDashboardFn();
        return;
    }
    bindAndActivate(modelIndex, false);
}

void ReceiverMatchController_prepareManualModelChange() {
    if (!initialized) return;
    if (autoModelMatchEnabled) setInhibited(true);
}

void ReceiverMatchController_manualModelActivated(uint8_t modelIndex) {
    if (!initialized || modelIndex == 0) return;
    match.pendingModelIndex = modelIndex;

    // Disabled matching uses manual selection and the normal preflight gate.
    if (!autoModelMatchEnabled) {
        setInhibited(false);
        hideDecision();
        match.linkOnline = linkIsOnline();
        match.state = RECEIVER_MATCH_WAITING_FOR_LINK;
        return;
    }

    // Offline selection waits for a fresh receiver identity before opening output.
    if (!match.linkOnline) {
        setInhibited(true);
        hideDecision();
        match.state = RECEIVER_MATCH_USER_CANCELLED;
        return;
    }

    ReceiverModelBinding binding;
    const ReceiverBindingLookup lookup = usingModelMatchIdentity()
        ? ReceiverProfileBindingStore_findModelMatch(
            match.identity.modelMatchId,
            binding)
        : (match.identity.serialNumber != 0
            ? ReceiverProfileBindingStore_findReceiver(
                match.identity.serialNumber,
                match.identity.hardwareId,
                binding)
            : RECEIVER_BINDING_NOT_FOUND);
    if (lookup == RECEIVER_BINDING_FOUND && binding.modelIndex == modelIndex) {
        confirmedSerial = match.identity.serialNumber;
        confirmedHardwareId = match.identity.hardwareId;
        confirmedModelMatchId = match.identity.modelMatchValid
            ? match.identity.modelMatchId
            : RECEIVER_MODEL_MATCH_DISABLED;
        confirmedUsesModelMatch = usingModelMatchIdentity();
        StartupPreflight_requireRecheck();
        match.state = RECEIVER_MATCH_PREFLIGHT_REQUIRED;
        hideDecision();
        return;
    }
    enterState(RECEIVER_MATCH_MANUAL_CONFIRMATION);
}

void ReceiverMatchController_modelCatalogChanged() {
    if (
        match.state == RECEIVER_MATCH_READY &&
        (confirmedSerial != 0 || confirmedUsesModelMatch)
    ) {
        ReceiverModelBinding binding;
        const ReceiverBindingLookup lookup = confirmedUsesModelMatch
            ? ReceiverProfileBindingStore_findModelMatch(
                confirmedModelMatchId, binding)
            : ReceiverProfileBindingStore_findReceiver(
                confirmedSerial, confirmedHardwareId, binding);
        if (lookup != RECEIVER_BINDING_FOUND) {
            setInhibited(true);
            match.state = RECEIVER_MATCH_USER_CANCELLED;
        }
    }
}
