#include "ReceiverFailsafeSync.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "CrsfDeviceManager.h"
#include "CrsfProtocol.h"
#include "CrsfTransportHealth.h"
#include "ModelManager.h"
#include "ReceiverFailsafeVerificationStore.h"
#include "ReceiverModelMatchManager.h"
#include "RuntimeSafety.h"
#include "SharedState.h"
#include "StartupPreflight.h"
#include "UiGlobalActions.h"
#include "UiManager.h"

namespace {

enum SyncState : uint8_t {
    SYNC_UNAVAILABLE = 0,
    SYNC_READY,
    SYNC_CONFIRM,
    SYNC_WRITING,
    SYNC_SUCCESS,
    SYNC_ERROR
};

struct SyncTarget {
    uint8_t parameterId = 0;
    uint8_t channel = 0;
    int32_t value = 0;
};

ReceiverFailsafeSync_NavigateFn navigateFn = nullptr;
ReceiverFailsafeSync_RedrawFn redrawFn = nullptr;
ModelConfig model;
uint8_t modelIndex = 1;
ReceiverFailsafeIdentity syncIdentity;
bool syncIdentityValid = false;
SyncTarget targets[CRSF_CHANNEL_COUNT];
uint8_t targetCount = 0;
uint8_t completedCount = 0;
uint8_t activeTarget = 0;
SyncState state = SYNC_UNAVAILABLE;
uint32_t writeStartedMs = 0;
char detail[80] = {0};

bool currentIdentity(ReceiverFailsafeIdentity &identity) {
    identity = ReceiverFailsafeIdentity();
    const uint32_t now = millis();
    for (uint8_t index = 0; index < CRSF_DEVICE_CACHE_MAX; index++) {
        CrsfDeviceSnapshot device;
        if (!CrsfDeviceManager_getDevice(index, device) ||
            device.address != CRSF_ADDRESS_CRSF_RECEIVER ||
            device.serialNumber == 0 ||
            device.serialNumber == 0x454C5253UL ||
            now - device.lastSeenMs > 2500U) continue;
        identity.type = RECEIVER_FAILSAFE_ID_SERIAL;
        identity.serialNumber = device.serialNumber;
        identity.hardwareId = device.hardwareId;
        return true;
    }

    ReceiverModelMatchSnapshot modelMatch;
    if (ReceiverModelMatchManager_snapshot(modelMatch) &&
        modelMatch.active && modelMatch.supported &&
        modelMatch.receiverIdValid && modelMatch.receiverId <= 63 &&
        now - modelMatch.updatedAtMs <= 10000U) {
        identity.type = RECEIVER_FAILSAFE_ID_MODEL_MATCH;
        identity.modelMatchId = modelMatch.receiverId;
        return true;
    }
    return false;
}

bool sameIdentity(
    const ReceiverFailsafeIdentity &left,
    const ReceiverFailsafeIdentity &right
) {
    if (left.type != right.type) return false;
    if (left.type == RECEIVER_FAILSAFE_ID_SERIAL) {
        return left.serialNumber == right.serialNumber &&
            (left.hardwareId == 0 || right.hardwareId == 0 ||
             left.hardwareId == right.hardwareId);
    }
    return left.type == RECEIVER_FAILSAFE_ID_MODEL_MATCH &&
        left.modelMatchId == right.modelMatchId;
}

bool linkReady(const char **reason = nullptr) {
    const CrsfTransportHealthSnapshot transport =
        CrsfTransportHealth_snapshot();
    if (!transport.moduleAlive) {
        if (reason != nullptr) *reason = "TX MODULE OFFLINE";
        return false;
    }
    TelemetryState telemetry;
    if (!SharedState_getTelemetry(telemetry, 0) || !telemetry.online) {
        if (reason != nullptr) *reason = "RECEIVER OFFLINE / NO LIVE LINK";
        return false;
    }
    return true;
}

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

bool containsIgnoreCase(const char *text, const char *needle) {
    if (text == nullptr || needle == nullptr || needle[0] == '\0') return false;
    for (const char *start = text; *start != '\0'; start++) {
        const char *a = start;
        const char *b = needle;
        while (*a != '\0' && *b != '\0' &&
            tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
            a++;
            b++;
        }
        if (*b == '\0') return true;
    }
    return false;
}

bool numericParameter(uint8_t type) {
    return type == CRSF_PARAMETER_UINT8 ||
        type == CRSF_PARAMETER_INT8 ||
        type == CRSF_PARAMETER_UINT16 ||
        type == CRSF_PARAMETER_INT16 ||
        type == CRSF_PARAMETER_UINT32 ||
        type == CRSF_PARAMETER_INT32;
}

int parseChannelNumber(const char *name) {
    if (
        name == nullptr ||
        (!containsIgnoreCase(name, "output") &&
         !containsIgnoreCase(name, "channel") &&
         !containsIgnoreCase(name, "ch"))
    ) {
        return -1;
    }
    for (const char *cursor = name; *cursor != '\0'; cursor++) {
        if (!isdigit((unsigned char)*cursor)) continue;
        int value = 0;
        while (isdigit((unsigned char)*cursor)) {
            value = value * 10 + (*cursor - '0');
            cursor++;
        }
        return value >= 1 && value <= CRSF_CHANNEL_COUNT ? value - 1 : -1;
    }
    return -1;
}

int parameterChannel(const CrsfParameterSnapshot &parameter) {
    int channel = parseChannelNumber(parameter.name);
    uint8_t parent = parameter.parentId;
    for (uint8_t depth = 0; channel < 0 && parent != 0 && depth < 4; depth++) {
        CrsfParameterSnapshot folder;
        if (!CrsfDeviceManager_getParameter(parent, folder)) break;
        channel = parseChannelNumber(folder.name);
        parent = folder.parentId;
    }
    return channel;
}

int8_t localPercent(uint8_t channel) {
    if (model.failsafe.mode == FAILSAFE_NEUTRAL) return 0;
    return model.failsafe.channelPercent[channel];
}

int32_t mapPercentToParameter(
    int8_t percent,
    const CrsfParameterSnapshot &parameter
) {
    const int64_t span = (int64_t)parameter.maximum - parameter.minimum;
    return parameter.minimum + (int32_t)(
        ((int64_t)percent + 100LL) * span / 200LL
    );
}

void discoverTargets() {
    targetCount = 0;
    completedCount = 0;
    activeTarget = 0;
    memset(targets, 0, sizeof(targets));

    const char *offlineReason = nullptr;
    if (!linkReady(&offlineReason)) {
        state = SYNC_UNAVAILABLE;
        snprintf(detail, sizeof(detail), "%s", offlineReason);
        return;
    }

    CrsfDeviceManagerStatus status;
    if (!CrsfDeviceManager_getStatus(status) ||
        status.activeDeviceAddress != CRSF_ADDRESS_CRSF_RECEIVER) {
        state = SYNC_UNAVAILABLE;
        snprintf(detail, sizeof(detail), "OPEN ELRS MODULE AND LOAD THE RECEIVER");
        return;
    }
    if (status.loadingParameters) {
        state = SYNC_UNAVAILABLE;
        snprintf(detail, sizeof(detail), "RECEIVER PARAMETERS ARE STILL LOADING");
        return;
    }
    if (model.failsafe.mode == FAILSAFE_HOLD) {
        state = SYNC_UNAVAILABLE;
        snprintf(detail, sizeof(detail), "HOLD HAS NO PORTABLE PWM POSITION WRITE");
        return;
    }

    bool channelUsed[CRSF_CHANNEL_COUNT] = {false};
    for (uint8_t id = 1; id <= CRSF_PARAMETER_CACHE_MAX; id++) {
        CrsfParameterSnapshot parameter;
        if (!CrsfDeviceManager_getParameter(id, parameter) ||
            parameter.hidden ||
            !numericParameter(parameter.type) ||
            !containsIgnoreCase(parameter.name, "failsafe") ||
            parameter.maximum <= parameter.minimum) {
            continue;
        }
        const bool positionParameter =
            containsIgnoreCase(parameter.name, "position") ||
            containsIgnoreCase(parameter.name, "pos") ||
            containsIgnoreCase(parameter.unit, "us");
        if (!positionParameter) continue;
        const int channel = parameterChannel(parameter);
        if (channel < 0 || channelUsed[channel]) continue;
        SyncTarget &target = targets[targetCount++];
        target.parameterId = id;
        target.channel = (uint8_t)channel;
        target.value = mapPercentToParameter(localPercent(channel), parameter);
        channelUsed[channel] = true;
        if (targetCount >= CRSF_CHANNEL_COUNT) break;
    }

    if (targetCount == 0) {
        state = SYNC_UNAVAILABLE;
        snprintf(detail, sizeof(detail), "NO IDENTIFIED PWM FAILSAFE PARAMETERS");
    } else {
        state = SYNC_READY;
        snprintf(detail, sizeof(detail), "%u RECEIVER OUTPUTS IDENTIFIED", targetCount);
    }
}

void fail(const char *message) {
    state = SYNC_ERROR;
    snprintf(detail, sizeof(detail), "%s", message);
    StartupPreflight_requireRecheck();
    RuntimeSafety_setManagementInhibit(false);
    redraw();
}

void finishSuccess() {
    state = SYNC_SUCCESS;
    ReceiverFailsafeIdentity identity;
    const bool haveFreshIdentity = currentIdentity(identity);
    if (haveFreshIdentity && syncIdentityValid &&
        !sameIdentity(identity, syncIdentity)) {
        fail("RECEIVER IDENTITY CHANGED DURING SYNC");
        return;
    }
    if (!haveFreshIdentity && syncIdentityValid) identity = syncIdentity;
    const uint32_t configurationHash =
        ReceiverFailsafeVerificationStore_configHash(model.failsafe);
    if (!haveFreshIdentity && !syncIdentityValid) {
        snprintf(
            detail,
            sizeof(detail),
            "READBACK VERIFIED / IDENTITY NOT PERSISTED"
        );
    } else if (!ReceiverFailsafeVerificationStore_save(
            modelIndex,
            identity,
            configurationHash
        )) {
        snprintf(
            detail,
            sizeof(detail),
            "READBACK OK / VERIFICATION SAVE FAILED"
        );
        state = SYNC_ERROR;
    } else {
        snprintf(
            detail,
            sizeof(detail),
            "RECEIVER VERIFIED %u OUTPUTS",
            completedCount
        );
    }
    StartupPreflight_requireRecheck();
    RuntimeSafety_setManagementInhibit(false);
    redraw();
}

void queueCurrent() {
    const char *offlineReason = nullptr;
    if (!linkReady(&offlineReason)) {
        fail(offlineReason);
        return;
    }
    if (activeTarget >= targetCount) {
        finishSuccess();
        return;
    }
    const SyncTarget &target = targets[activeTarget];
    if (!CrsfDeviceManager_requestWriteInt(target.parameterId, target.value)) {
        fail("RECEIVER PARAMETER ENGINE BUSY");
        return;
    }
    writeStartedMs = millis();
}

void beginSync() {
    ReceiverFailsafeIdentity identity;
    if (currentIdentity(identity)) {
        syncIdentity = identity;
        syncIdentityValid = true;
    }
    RuntimeSafety_setManagementInhibit(true);
    state = SYNC_WRITING;
    completedCount = 0;
    activeTarget = 0;
    snprintf(detail, sizeof(detail), "WRITING OUTPUT 1 OF %u", targetCount);
    queueCurrent();
    redraw();
}

void activate() {
    if (state == SYNC_READY) {
        state = SYNC_CONFIRM;
        snprintf(detail, sizeof(detail), "TAP AGAIN TO WRITE RECEIVER FAILSAFE");
        redraw();
    } else if (state == SYNC_CONFIRM) {
        beginSync();
    } else if (state == SYNC_ERROR || state == SYNC_SUCCESS) {
        discoverTargets();
        redraw();
    }
}

const char *stateName() {
    if (state == SYNC_READY) return "READY";
    if (state == SYNC_CONFIRM) return "CONFIRM WRITE";
    if (state == SYNC_WRITING) return "VERIFYING";
    if (state == SYNC_SUCCESS) return "SYNCED";
    if (state == SYNC_ERROR) return "FAILED";
    return "UNAVAILABLE";
}

}  // namespace

void ReceiverFailsafeSync_begin(
    ReceiverFailsafeSync_NavigateFn navigateCallback,
    ReceiverFailsafeSync_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

void ReceiverFailsafeSync_open() {
    modelIndex = 1;
    syncIdentity = ReceiverFailsafeIdentity();
    syncIdentityValid = false;
    if (!SharedState_getActiveModel(
            model,
            modelIndex,
            pdMS_TO_TICKS(10)
        )) {
        model = ModelManager_createDefaultModel(modelIndex);
    }
    discoverTargets();
    if (state == SYNC_READY) {
        syncIdentityValid = currentIdentity(syncIdentity);
    }
    ReceiverFailsafeIdentity identity;
    if (state == SYNC_READY && currentIdentity(identity) &&
        ReceiverFailsafeVerificationStore_matches(
            modelIndex,
            identity,
            ReceiverFailsafeVerificationStore_configHash(model.failsafe)
        )) {
        snprintf(
            detail,
            sizeof(detail),
            "%u OUTPUTS / CURRENT CONFIG VERIFIED",
            targetCount
        );
    }
    navigate(SCREEN_RX_FAILSAFE_SYNC);
}

bool ReceiverFailsafeSync_ownsScreen(UiScreen screen) {
    return screen == SCREEN_RX_FAILSAFE_SYNC;
}

void ReceiverFailsafeSync_render() {
    static char labels[4][84];
    static const char *items[4];
    snprintf(labels[0], sizeof(labels[0]), "LOCAL MODE  %s",
        model.failsafe.mode == FAILSAFE_NEUTRAL ? "NEUTRAL" :
        (model.failsafe.mode == FAILSAFE_CUSTOM ? "CUSTOM" : "HOLD"));
    snprintf(labels[1], sizeof(labels[1]), "OUTPUTS  %u", targetCount);
    snprintf(labels[2], sizeof(labels[2]), "STATUS  %s", stateName());
    snprintf(labels[3], sizeof(labels[3]), "%s", detail);
    for (int row = 0; row < 4; row++) items[row] = labels[row];
    UiManager_showMenuList(
        "RECEIVER FAILSAFE SYNC",
        "ACKNOWLEDGED ELRS PARAMETERS",
        items,
        4,
        3,
        "ONLY IDENTIFIED RECEIVER OUTPUTS ARE WRITTEN"
    );
}

void ReceiverFailsafeSync_update(UiScreen currentScreen) {
    if (currentScreen != SCREEN_RX_FAILSAFE_SYNC || state != SYNC_WRITING) return;
    const char *offlineReason = nullptr;
    if (!linkReady(&offlineReason)) {
        fail(offlineReason);
        return;
    }
    if (millis() - writeStartedMs > 3500U) {
        fail("RECEIVER CONFIRMATION TIMED OUT");
        return;
    }
    const SyncTarget &target = targets[activeTarget];
    CrsfParameterSnapshot parameter;
    if (!CrsfDeviceManager_getParameter(target.parameterId, parameter)) {
        fail("PARAMETER DISAPPEARED DURING WRITE");
        return;
    }
    if (parameter.writePending) return;
    if (parameter.value != target.value) {
        fail("RECEIVER READBACK DID NOT MATCH");
        return;
    }
    completedCount++;
    activeTarget++;
    if (activeTarget < targetCount) {
        snprintf(
            detail, sizeof(detail),
            "WRITING OUTPUT %u OF %u",
            activeTarget + 1,
            targetCount
        );
    }
    queueCurrent();
}

void ReceiverFailsafeSync_handleBack() {
    if (state == SYNC_WRITING) return;
    RuntimeSafety_setManagementInhibit(false);
    navigate(SCREEN_ADV_FAILSAFE);
}

void ReceiverFailsafeSync_handleInput(bool left, bool right, bool mid) {
    if (left) ReceiverFailsafeSync_handleBack();
    else if (right || mid) activate();
}

void ReceiverFailsafeSync_handleTouch(int itemOrAction) {
    if (itemOrAction == UI_GLOBAL_ACTION_SAVE) {
        ReceiverFailsafeSync_handleBack();
    } else if (itemOrAction == 3) {
        activate();
    }
}
