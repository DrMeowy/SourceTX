#include "ReceiverModelMatchManager.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "CrsfDeviceManager.h"
#include "CrsfProtocol.h"
#include "Debug.h"
#include "ReceiverProfileBindingStore.h"

namespace {

constexpr uint32_t PROBE_RETRY_MS = 500;
constexpr uint32_t OPERATION_TIMEOUT_MS = 7000;
constexpr uint8_t MODEL_ID_UNKNOWN = 255;

enum Operation : uint8_t {
    OPERATION_NONE = 0,
    OPERATION_CONFIGURE,
    OPERATION_VERIFY
};

ReceiverModelMatchSnapshot state;
Operation operation = OPERATION_NONE;
uint32_t nextActionMs = 0;
uint32_t stageStartedMs = 0;
uint8_t moduleReceiverParameter = 0;
uint8_t moduleModelMatchParameter = 0;
uint8_t receiverModelIdParameter = 0;
int32_t modelMatchOnValue = 1;
int32_t modelMatchOffValue = 0;
bool moduleModelMatchIsOn = false;
bool initialized = false;

bool timeReached(uint32_t now, uint32_t deadline) {
    return (int32_t)(now - deadline) >= 0;
}

bool hasDevice(uint8_t address) {
    for (uint8_t index = 0; index < CRSF_DEVICE_CACHE_MAX; index++) {
        CrsfDeviceSnapshot device;
        if (CrsfDeviceManager_getDevice(index, device) &&
            device.address == address) return true;
    }
    return false;
}

bool containsInsensitive(const char *text, const char *needle) {
    if (text == nullptr || needle == nullptr || needle[0] == '\0') {
        return false;
    }
    for (const char *start = text; *start != '\0'; start++) {
        const char *left = start;
        const char *right = needle;
        while (*left != '\0' && *right != '\0' &&
               tolower((unsigned char)*left) ==
               tolower((unsigned char)*right)) {
            left++;
            right++;
        }
        if (*right == '\0') return true;
    }
    return false;
}

bool optionIndex(
    uint8_t parameterId,
    const char *wanted,
    int32_t &out
) {
    char options[CRSF_PARAMETER_OPTIONS_MAX];
    if (!CrsfDeviceManager_getParameterOptions(
            parameterId, options, sizeof(options))) return false;

    const char *cursor = options;
    int32_t index = 0;
    while (*cursor != '\0') {
        const char *end = strchr(cursor, ';');
        const size_t length = end == nullptr
            ? strlen(cursor)
            : (size_t)(end - cursor);
        char token[24];
        const size_t copyLength = length < sizeof(token) - 1
            ? length
            : sizeof(token) - 1;
        memcpy(token, cursor, copyLength);
        token[copyLength] = '\0';
        if (containsInsensitive(token, wanted)) {
            out = index;
            return true;
        }
        if (end == nullptr) break;
        cursor = end + 1;
        index++;
    }
    return false;
}

bool parseModelId(const CrsfParameterSnapshot &parameter, uint8_t &out) {
    int32_t value = parameter.value;
    if (
        parameter.type == CRSF_PARAMETER_INFO ||
        parameter.type == CRSF_PARAMETER_STRING
    ) {
        if (containsInsensitive(parameter.valueText, "off") ||
            containsInsensitive(parameter.valueText, "disabled")) {
            out = MODEL_ID_UNKNOWN;
            return true;
        }
        char *end = nullptr;
        const long parsed = strtol(parameter.valueText, &end, 0);
        if (end == parameter.valueText) return false;
        value = (int32_t)parsed;
    } else if (parameter.type == CRSF_PARAMETER_TEXT_SELECTION) {
        // Some receivers expose Model ID as a numeric selection list. The
        // selection index is the value in that format.
        char options[CRSF_PARAMETER_OPTIONS_MAX];
        if (CrsfDeviceManager_getParameterOptions(
                parameter.id, options, sizeof(options))) {
            const char *cursor = options;
            int32_t index = 0;
            while (*cursor != '\0') {
                const char *end = strchr(cursor, ';');
                const size_t length = end == nullptr
                    ? strlen(cursor)
                    : (size_t)(end - cursor);
                char token[20];
                const size_t copyLength = length < sizeof(token) - 1
                    ? length
                    : sizeof(token) - 1;
                memcpy(token, cursor, copyLength);
                token[copyLength] = '\0';
                if (containsInsensitive(token, "off") ||
                    containsInsensitive(token, "disabled")) {
                    value = MODEL_ID_UNKNOWN;
                    break;
                }
                char *numberEnd = nullptr;
                const long parsed = strtol(token, &numberEnd, 0);
                if (numberEnd != token && *numberEnd == '\0' &&
                    index == parameter.value) {
                    value = (int32_t)parsed;
                    break;
                }
                if (end == nullptr) break;
                cursor = end + 1;
                index++;
            }
        }
    }
    if (value < 0 || value > MODEL_ID_UNKNOWN) return false;
    out = (uint8_t)value;
    return true;
}

bool findReceiverModelIdParameter(uint8_t &id, uint8_t &value) {
    for (uint8_t candidate = 1; candidate <= CRSF_PARAMETER_CACHE_MAX;
         candidate++) {
        CrsfParameterSnapshot parameter;
        if (!CrsfDeviceManager_getParameter(candidate, parameter) ||
            parameter.hidden || parameter.type == CRSF_PARAMETER_FOLDER) {
            continue;
        }
        if (!containsInsensitive(parameter.name, "model id") &&
            !containsInsensitive(parameter.name, "modelid")) continue;
        if (!parseModelId(parameter, value)) return false;
        id = candidate;
        return true;
    }
    return false;
}

bool findModuleParameters() {
    moduleReceiverParameter = 0;
    moduleModelMatchParameter = 0;
    modelMatchOnValue = 1;
    modelMatchOffValue = 0;

    for (uint8_t candidate = 1; candidate <= CRSF_PARAMETER_CACHE_MAX;
         candidate++) {
        CrsfParameterSnapshot parameter;
        if (!CrsfDeviceManager_getParameter(candidate, parameter) ||
            parameter.hidden || parameter.type == CRSF_PARAMETER_FOLDER) {
            continue;
        }
        if (
            moduleReceiverParameter == 0 &&
            (strcmp(parameter.name, "Receiver") == 0 ||
             strcmp(parameter.name, "Receiver ID") == 0)
        ) {
            if (
                parameter.type == CRSF_PARAMETER_UINT8 ||
                parameter.type == CRSF_PARAMETER_INT8 ||
                parameter.type == CRSF_PARAMETER_TEXT_SELECTION
            ) moduleReceiverParameter = candidate;
        }
        if (
            moduleModelMatchParameter == 0 &&
            containsInsensitive(parameter.name, "model match")
        ) {
            if (parameter.type == CRSF_PARAMETER_TEXT_SELECTION) {
                int32_t onValue = 1;
                int32_t offValue = 0;
                optionIndex(candidate, "on", onValue);
                optionIndex(candidate, "off", offValue);
                modelMatchOnValue = onValue;
                modelMatchOffValue = offValue;
            } else if (
                parameter.type == CRSF_PARAMETER_UINT8 ||
                parameter.type == CRSF_PARAMETER_INT8
            ) {
                modelMatchOnValue = 1;
                modelMatchOffValue = 0;
            } else continue;
            moduleModelMatchParameter = candidate;
        }
    }
    return moduleReceiverParameter != 0 && moduleModelMatchParameter != 0;
}

void setStage(ReceiverModelMatchState next) {
    state.state = next;
    state.updatedAtMs = millis();
    stageStartedMs = state.updatedAtMs;
}

void fail(const char *reason) {
    state.operationFailed = true;
    state.operationSucceeded = false;
    state.supported = false;
    setStage(RECEIVER_MM_FAILED);
    DEBUG_PRINTF("[RXMATCH] Model Match failed: %s\n", reason);
}

void beginReceiverLoad() {
    if (CrsfDeviceManager_requestParameterLoad(
            CRSF_ADDRESS_CRSF_RECEIVER)) {
        setStage(RECEIVER_MM_LOADING_RECEIVER);
        return;
    }
    nextActionMs = millis() + PROBE_RETRY_MS;
}

void beginModuleProbe() {
    setStage(RECEIVER_MM_PROBING_MODULE);
    nextActionMs = 0;
}

void beginModuleLoad() {
    if (CrsfDeviceManager_requestParameterLoad(
            CRSF_ADDRESS_CRSF_TRANSMITTER)) {
        setStage(RECEIVER_MM_LOADING_MODULE);
        return;
    }
    nextActionMs = millis() + PROBE_RETRY_MS;
}

bool parameterWriteComplete(uint8_t id, int32_t expected) {
    CrsfParameterSnapshot parameter;
    return CrsfDeviceManager_getParameter(id, parameter) &&
        !parameter.writePending && parameter.value == expected;
}

void prepareVerification() {
    state.moduleReady = true;
    setStage(RECEIVER_MM_VERIFYING_RECEIVER);
    beginReceiverLoad();
}

void updateReceiverLoad(uint32_t now) {
    CrsfDeviceManagerStatus status;
    if (!CrsfDeviceManager_getStatus(status)) return;
    if (status.loadingParameters) {
        if (now - stageStartedMs > OPERATION_TIMEOUT_MS) {
            fail("RECEIVER PARAMETERS TIMED OUT");
        }
        return;
    }
    uint8_t parameterId = 0;
    uint8_t modelId = MODEL_ID_UNKNOWN;
    if (
        status.activeDeviceAddress != CRSF_ADDRESS_CRSF_RECEIVER ||
        !findReceiverModelIdParameter(parameterId, modelId)
    ) {
        fail("RECEIVER MODEL ID NOT AVAILABLE");
        return;
    }
    receiverModelIdParameter = parameterId;
    state.receiverId = modelId;
    state.receiverIdValid = true;
    state.supported = true;
    state.operationFailed = false;
    if (operation == OPERATION_NONE) {
        setStage(RECEIVER_MM_READY);
        return;
    }
    if (state.targetId == modelId && operation == OPERATION_VERIFY) {
        state.operationSucceeded = true;
        setStage(RECEIVER_MM_SUCCESS);
        return;
    }
    if (state.targetId == modelId && operation == OPERATION_CONFIGURE) {
        // The assignment already succeeded. Avoid another write cycle.
        state.operationSucceeded = true;
        setStage(RECEIVER_MM_SUCCESS);
        return;
    }
    fail("RECEIVER DID NOT ACCEPT MODEL ID");
}

void updateModuleLoad(uint32_t now) {
    CrsfDeviceManagerStatus status;
    if (!CrsfDeviceManager_getStatus(status)) return;
    if (status.loadingParameters) {
        if (now - stageStartedMs > OPERATION_TIMEOUT_MS) {
            fail("MODULE PARAMETERS TIMED OUT");
        }
        return;
    }
    if (
        status.activeDeviceAddress != CRSF_ADDRESS_CRSF_TRANSMITTER ||
        !findModuleParameters()
    ) {
        fail("MODEL MATCH PARAMETERS NOT AVAILABLE");
        return;
    }
    state.moduleReady = true;
    CrsfParameterSnapshot matchParameter;
    if (!CrsfDeviceManager_getParameter(
            moduleModelMatchParameter, matchParameter)) {
        fail("MODEL MATCH PARAMETER UNREADABLE");
        return;
    }
    moduleModelMatchIsOn = matchParameter.value == modelMatchOnValue;

    if (operation == OPERATION_VERIFY) {
        CrsfParameterSnapshot receiverParameter;
        if (!CrsfDeviceManager_getParameter(
                moduleReceiverParameter, receiverParameter)) {
            fail("RECEIVER ID PARAMETER UNREADABLE");
            return;
        }
        state.moduleReceiverId = receiverParameter.value < 0 ||
            receiverParameter.value > MODEL_ID_UNKNOWN
            ? MODEL_ID_UNKNOWN
            : (uint8_t)receiverParameter.value;
        state.modelMatchEnabled = moduleModelMatchIsOn;
        if (receiverParameter.value != state.targetId) {
            if (CrsfDeviceManager_requestWriteInt(
                    moduleReceiverParameter, state.targetId)) {
                setStage(RECEIVER_MM_WAITING_RECEIVER_ID);
            }
            return;
        }
        if (!moduleModelMatchIsOn) {
            setStage(RECEIVER_MM_WRITING_MATCH_ON);
        } else {
            prepareVerification();
        }
        return;
    }

    CrsfParameterSnapshot receiverParameter;
    if (CrsfDeviceManager_getParameter(
            moduleReceiverParameter, receiverParameter)) {
        state.moduleReceiverId = receiverParameter.value < 0 ||
            receiverParameter.value > MODEL_ID_UNKNOWN
            ? MODEL_ID_UNKNOWN
            : (uint8_t)receiverParameter.value;
    }
    state.modelMatchEnabled = moduleModelMatchIsOn;

    // ELRS commits Receiver ID when Model Match changes from Off to On.
    if (moduleModelMatchIsOn) {
        setStage(RECEIVER_MM_WRITING_MATCH_OFF);
    } else {
        setStage(RECEIVER_MM_WRITING_RECEIVER_ID);
    }
}

void updateWriteState(uint32_t now) {
    if (now - stageStartedMs > OPERATION_TIMEOUT_MS) {
        fail("MODEL MATCH WRITE TIMED OUT");
        return;
    }

    switch (state.state) {
        case RECEIVER_MM_WRITING_MATCH_OFF:
            if (CrsfDeviceManager_requestWriteInt(
                    moduleModelMatchParameter, modelMatchOffValue)) {
                setStage(RECEIVER_MM_WAITING_MATCH_OFF);
            }
            break;
        case RECEIVER_MM_WAITING_MATCH_OFF:
            if (parameterWriteComplete(
                    moduleModelMatchParameter, modelMatchOffValue)) {
                moduleModelMatchIsOn = false;
                setStage(RECEIVER_MM_WRITING_RECEIVER_ID);
            }
            break;
        case RECEIVER_MM_WRITING_RECEIVER_ID: {
            CrsfParameterSnapshot parameter;
            if (!CrsfDeviceManager_getParameter(
                    moduleReceiverParameter, parameter)) break;
            if (parameter.value == state.targetId) {
                setStage(RECEIVER_MM_WRITING_MATCH_ON);
            } else if (CrsfDeviceManager_requestWriteInt(
                           moduleReceiverParameter, state.targetId)) {
                setStage(RECEIVER_MM_WAITING_RECEIVER_ID);
            }
            break;
        }
        case RECEIVER_MM_WAITING_RECEIVER_ID:
            if (parameterWriteComplete(
                    moduleReceiverParameter, state.targetId)) {
                setStage(RECEIVER_MM_WRITING_MATCH_ON);
            }
            break;
        case RECEIVER_MM_WRITING_MATCH_ON:
            if (CrsfDeviceManager_requestWriteInt(
                    moduleModelMatchParameter, modelMatchOnValue)) {
                setStage(RECEIVER_MM_WAITING_MATCH_ON);
            }
            break;
        case RECEIVER_MM_WAITING_MATCH_ON:
            if (parameterWriteComplete(
                    moduleModelMatchParameter, modelMatchOnValue)) {
                moduleModelMatchIsOn = true;
                prepareVerification();
            }
            break;
        default:
            break;
    }
}

}  // namespace

bool ReceiverModelMatchManager_begin() {
    if (initialized) return true;
    initialized = true;
    state = ReceiverModelMatchSnapshot();
    state.receiverId = MODEL_ID_UNKNOWN;
    state.moduleReceiverId = MODEL_ID_UNKNOWN;
    state.targetId = MODEL_ID_UNKNOWN;
    DEBUG_PRINTLN("[SYSTEM] Receiver Model Match manager ready");
    return true;
}

void ReceiverModelMatchManager_startProbe() {
    if (!initialized) ReceiverModelMatchManager_begin();
    state = ReceiverModelMatchSnapshot();
    state.active = true;
    state.receiverId = MODEL_ID_UNKNOWN;
    state.moduleReceiverId = MODEL_ID_UNKNOWN;
    state.targetId = MODEL_ID_UNKNOWN;
    operation = OPERATION_NONE;
    setStage(RECEIVER_MM_PROBING_RECEIVER);
    nextActionMs = 0;
}

void ReceiverModelMatchManager_cancel() {
    state = ReceiverModelMatchSnapshot();
    state.receiverId = MODEL_ID_UNKNOWN;
    state.moduleReceiverId = MODEL_ID_UNKNOWN;
    state.targetId = MODEL_ID_UNKNOWN;
    operation = OPERATION_NONE;
    nextActionMs = 0;
}

void ReceiverModelMatchManager_update(bool linkOnline) {
    if (!initialized) ReceiverModelMatchManager_begin();
    if (!linkOnline) {
        if (state.active) ReceiverModelMatchManager_cancel();
        return;
    }
    if (!state.active) return;

    const uint32_t now = millis();
    switch (state.state) {
        case RECEIVER_MM_PROBING_RECEIVER:
            if (!timeReached(now, nextActionMs)) break;
            if (hasDevice(CRSF_ADDRESS_CRSF_RECEIVER)) {
                beginReceiverLoad();
            } else {
                CrsfDeviceManager_requestDeviceProbe(
                    CRSF_ADDRESS_CRSF_RECEIVER);
                nextActionMs = now + PROBE_RETRY_MS;
            }
            break;
        case RECEIVER_MM_LOADING_RECEIVER:
            updateReceiverLoad(now);
            break;
        case RECEIVER_MM_PROBING_MODULE:
            if (!timeReached(now, nextActionMs)) break;
            if (hasDevice(CRSF_ADDRESS_CRSF_TRANSMITTER)) {
                beginModuleLoad();
            } else {
                CrsfDeviceManager_requestDeviceProbe(
                    CRSF_ADDRESS_CRSF_TRANSMITTER);
                nextActionMs = now + PROBE_RETRY_MS;
            }
            break;
        case RECEIVER_MM_LOADING_MODULE:
            updateModuleLoad(now);
            break;
        case RECEIVER_MM_WRITING_MATCH_OFF:
        case RECEIVER_MM_WAITING_MATCH_OFF:
        case RECEIVER_MM_WRITING_RECEIVER_ID:
        case RECEIVER_MM_WAITING_RECEIVER_ID:
        case RECEIVER_MM_WRITING_MATCH_ON:
        case RECEIVER_MM_WAITING_MATCH_ON:
            updateWriteState(now);
            break;
        case RECEIVER_MM_VERIFYING_RECEIVER:
            if (timeReached(now, nextActionMs)) beginReceiverLoad();
            break;
        default:
            break;
    }

    if (
        state.active && state.state != RECEIVER_MM_READY &&
        state.state != RECEIVER_MM_SUCCESS &&
        state.state != RECEIVER_MM_FAILED &&
        stageStartedMs != 0 && now - stageStartedMs > OPERATION_TIMEOUT_MS
    ) {
        fail("OPERATION TIMED OUT");
    }
}

bool ReceiverModelMatchManager_requestConfigure(uint8_t modelMatchId) {
    if (!initialized) ReceiverModelMatchManager_begin();
    if (
        modelMatchId == MODEL_ID_UNKNOWN ||
        modelMatchId > RECEIVER_MODEL_MATCH_MAX_ID ||
        !state.active ||
        (state.state != RECEIVER_MM_READY &&
         state.state != RECEIVER_MM_SUCCESS &&
         state.state != RECEIVER_MM_FAILED)
    ) return false;
    operation = OPERATION_CONFIGURE;
    state.operationSucceeded = false;
    state.operationFailed = false;
    state.targetId = modelMatchId;
    state.moduleReady = false;
    beginModuleProbe();
    return true;
}

bool ReceiverModelMatchManager_requestVerify(uint8_t modelMatchId) {
    if (!initialized) ReceiverModelMatchManager_begin();
    if (
        modelMatchId == MODEL_ID_UNKNOWN ||
        modelMatchId > RECEIVER_MODEL_MATCH_MAX_ID ||
        !state.active ||
        (state.state != RECEIVER_MM_READY &&
         state.state != RECEIVER_MM_SUCCESS)
    ) return false;
    operation = OPERATION_VERIFY;
    state.operationSucceeded = false;
    state.operationFailed = false;
    state.targetId = modelMatchId;
    state.moduleReady = false;
    beginModuleProbe();
    return true;
}

bool ReceiverModelMatchManager_snapshot(ReceiverModelMatchSnapshot &out) {
    if (!initialized) return false;
    out = state;
    return true;
}
