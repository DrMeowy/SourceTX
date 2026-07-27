#include "ReceiverFailsafeSync.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "CrsfDeviceManager.h"
#include "CrsfProtocol.h"
#include "ModelManager.h"
#include "SharedState.h"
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
SyncTarget targets[CRSF_CHANNEL_COUNT];
uint8_t targetCount = 0;
uint8_t completedCount = 0;
uint8_t activeTarget = 0;
SyncState state = SYNC_UNAVAILABLE;
uint32_t writeStartedMs = 0;
char detail[80] = {0};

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
    redraw();
}

void queueCurrent() {
    if (activeTarget >= targetCount) {
        state = SYNC_SUCCESS;
        snprintf(detail, sizeof(detail), "RECEIVER VERIFIED %u OUTPUTS", completedCount);
        redraw();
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
    uint8_t index = 1;
    if (!SharedState_getActiveModel(model, index)) {
        model = ModelManager_createDefaultModel(index);
    }
    discoverTargets();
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
