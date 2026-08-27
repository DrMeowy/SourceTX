#include "CrsfDeviceManager.h"

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <string.h>

#include "Config.h"
#include "CrsfProtocol.h"
#include "CrsfParameterCodec.h"
#include "Debug.h"

namespace {

constexpr uint32_t SCAN_WINDOW_MS = 1200;
constexpr uint32_t REQUEST_TIMEOUT_MS = 350;
constexpr uint32_t MANAGEMENT_GAP_MS = 24;
constexpr uint32_t WRITE_CONFIRM_DELAY_MS = 160;
constexpr uint16_t PARAMETER_ASSEMBLY_MAX = 256;
constexpr uint32_t STATE_MUTEX_TIMEOUT_MS = 20;
// Selection labels are sparse: most CRSF parameters do not have an option list. A shared compact pool
// retains long lists without reserving 256 bytes in every one of the 49 parameter cache entries.
constexpr uint16_t PARAMETER_OPTIONS_POOL_MAX = 2048;

enum PendingKind : uint8_t {
    PENDING_NONE = 0,
    PENDING_PING,
    PENDING_READ,
    PENDING_WRITE,
    PENDING_COMMAND,
    PENDING_ELRS_STATUS
};

struct PendingRequest {
    PendingKind kind = PENDING_NONE;
    uint8_t destination = 0;
    uint8_t parameterId = 0;
    uint8_t chunk = 0;
    uint8_t data[4] = {0};
    uint8_t dataLength = 0;
};

SemaphoreHandle_t stateMutex = nullptr;
CrsfDeviceSnapshot devices[CRSF_DEVICE_CACHE_MAX];
CrsfParameterSnapshot parameters[CRSF_PARAMETER_CACHE_MAX + 1];
char parameterOptionsPool[PARAMETER_OPTIONS_POOL_MAX];
char parameterOptionsScratch[CRSF_PARAMETER_OPTIONS_MAX];
uint16_t parameterOptionsOffset[CRSF_PARAMETER_CACHE_MAX + 1];
uint16_t parameterOptionsLength[CRSF_PARAMETER_CACHE_MAX + 1];
uint16_t parameterOptionsUsed = 0;
CrsfDeviceManagerStatus managerStatus;
PendingRequest pending;

uint32_t scanStartedMs = 0;
uint32_t nextManagementTxMs = 0;
bool waitingForParameter = false;
uint8_t waitingAddress = 0;
uint8_t waitingParameter = 0;
uint8_t waitingChunk = 0;
uint8_t waitingRetries = 0;
uint32_t waitingStartedMs = 0;

uint8_t nextParameterToLoad = 0;
uint8_t parameterLoadLimit = 0;
uint8_t assemblyParameter = 0;
uint8_t assemblyNextChunk = 0;
uint16_t assemblyLength = 0;
uint8_t assembly[PARAMETER_ASSEMBLY_MAX];

bool writeConfirmationPending = false;
uint8_t writeConfirmationParameter = 0;
uint32_t writeConfirmationAtMs = 0;
uint32_t nextElrsStatusPollMs = 0;
bool elrsStatusPollInitialized = false;

bool timeReached(uint32_t nowMs, uint32_t deadlineMs) {
    return (int32_t)(nowMs - deadlineMs) >= 0;
}

uint32_t readBe32(const uint8_t *data) {
    return
        ((uint32_t)data[0] << 24) |
        ((uint32_t)data[1] << 16) |
        ((uint32_t)data[2] << 8) |
        data[3];
}

void copyBounded(char *destination, size_t size, const char *source) {
    if (destination == nullptr || size == 0) return;
    if (source == nullptr) {
        destination[0] = '\0';
        return;
    }
    strncpy(destination, source, size - 1);
    destination[size - 1] = '\0';
}

const uint8_t *consumeString(
    const uint8_t *cursor,
    const uint8_t *end,
    char *destination,
    size_t destinationSize
) {
    if (cursor >= end) {
        copyBounded(destination, destinationSize, "");
        return nullptr;
    }

    size_t length = 0;
    while (cursor + length < end && cursor[length] != 0) length++;
    if (cursor + length >= end) return nullptr;

    const size_t copyLength =
        length < destinationSize - 1 ? length : destinationSize - 1;
    memcpy(destination, cursor, copyLength);
    destination[copyLength] = '\0';
    return cursor + length + 1;
}

void clearParametersLocked() {
    memset(parameters, 0, sizeof(parameters));
    memset(parameterOptionsOffset, 0, sizeof(parameterOptionsOffset));
    memset(parameterOptionsLength, 0, sizeof(parameterOptionsLength));
    parameterOptionsUsed = 0;
    managerStatus.parametersExpected = 0;
    managerStatus.parametersLoaded = 0;
    managerStatus.lastRequestedParameter = 0;
    managerStatus.parametersTruncated = false;
    managerStatus.loadingParameters = false;
    nextParameterToLoad = 0;
    parameterLoadLimit = 0;
    waitingForParameter = false;
    assemblyLength = 0;
    writeConfirmationPending = false;
}

void removeParameterOptionsLocked(uint8_t parameterId) {
    if (parameterId > CRSF_PARAMETER_CACHE_MAX) return;
    const uint16_t oldLength = parameterOptionsLength[parameterId];
    if (oldLength == 0) return;

    const uint16_t oldOffset = parameterOptionsOffset[parameterId];
    const uint16_t tailOffset = oldOffset + oldLength;
    const uint16_t tailLength = parameterOptionsUsed - tailOffset;
    if (tailLength > 0) {
        memmove(
            parameterOptionsPool + oldOffset,
            parameterOptionsPool + tailOffset,
            tailLength
        );
    }
    parameterOptionsUsed -= oldLength;
    parameterOptionsOffset[parameterId] = 0;
    parameterOptionsLength[parameterId] = 0;

    for (uint8_t id = 1; id <= CRSF_PARAMETER_CACHE_MAX; id++) {
        if (
            parameterOptionsLength[id] > 0 &&
            parameterOptionsOffset[id] > oldOffset
        ) {
            parameterOptionsOffset[id] -= oldLength;
        }
    }
}

bool storeParameterOptionsLocked(uint8_t parameterId, const char *options) {
    if (parameterId == 0 || parameterId > CRSF_PARAMETER_CACHE_MAX) {
        return false;
    }
    removeParameterOptionsLocked(parameterId);
    if (options == nullptr || options[0] == '\0') return false;

    const size_t optionBytes = strlen(options) + 1;
    if (
        optionBytes > CRSF_PARAMETER_OPTIONS_MAX ||
        optionBytes > PARAMETER_OPTIONS_POOL_MAX - parameterOptionsUsed
    ) {
        return false;
    }
    const uint16_t offset = parameterOptionsUsed;
    memcpy(parameterOptionsPool + offset, options, optionBytes);
    parameterOptionsOffset[parameterId] = offset;
    parameterOptionsLength[parameterId] = (uint16_t)optionBytes;
    parameterOptionsUsed += (uint16_t)optionBytes;
    return true;
}

bool queueReadLocked(uint8_t address, uint8_t parameterId, uint8_t chunk) {
    if (pending.kind != PENDING_NONE) return false;
    pending.kind = PENDING_READ;
    pending.destination = address;
    pending.parameterId = parameterId;
    pending.chunk = chunk;
    pending.dataLength = 0;
    managerStatus.lastRequestedParameter = parameterId;
    return true;
}

void queueNextParameterLocked() {
    if (!managerStatus.loadingParameters) return;

    if (nextParameterToLoad == 0) nextParameterToLoad = 1;
    if (nextParameterToLoad > parameterLoadLimit) {
        managerStatus.loadingParameters = false;
        return;
    }

    queueReadLocked(
        managerStatus.activeDeviceAddress,
        nextParameterToLoad,
        0
    );
}

void finishCurrentParameterLocked() {
    waitingForParameter = false;
    waitingRetries = 0;
    nextParameterToLoad++;
    queueNextParameterLocked();
}

void handleDeviceInfoLocked(
    uint8_t origin,
    const uint8_t *data,
    uint8_t dataLength
) {
    char deviceName[28];
    const uint8_t *end = data + dataLength;
    const uint8_t *cursor = consumeString(
        data,
        end,
        deviceName,
        sizeof(deviceName)
    );
    if (cursor == nullptr || end - cursor < 14) return;

    const uint32_t serialNumber = readBe32(cursor);

    int slot = -1;
    for (uint8_t index = 0; index < CRSF_DEVICE_CACHE_MAX; index++) {
        // Receiver address 0xEC is shared; serial separates cache entries.
        const bool sameReceiverIdentity =
            origin != CRSF_ADDRESS_CRSF_RECEIVER ||
            devices[index].serialNumber == serialNumber;
        if (
            devices[index].valid && devices[index].address == origin &&
            sameReceiverIdentity
        ) {
            slot = index;
            break;
        }
        if (slot < 0 && !devices[index].valid) slot = index;
    }
    if (slot < 0) return;

    const bool wasNew = !devices[slot].valid;
    CrsfDeviceSnapshot &device = devices[slot];
    device.valid = true;
    device.address = origin;
    copyBounded(device.name, sizeof(device.name), deviceName);
    device.serialNumber = serialNumber;
    device.hardwareId = readBe32(cursor + 4);
    device.firmwareId = readBe32(cursor + 8);
    device.parameterCount = cursor[12];
    device.parameterVersion = cursor[13];
    device.lastSeenMs = millis();
    if (wasNew) managerStatus.deviceCount++;

    DEBUG_PRINTF(
        "[CRSF] Device 0x%02X: %s, serial 0x%08lX, hardware 0x%08lX, firmware 0x%08lX, %u params\n",
        origin,
        device.name,
        (unsigned long)device.serialNumber,
        (unsigned long)device.hardwareId,
        (unsigned long)device.firmwareId,
        device.parameterCount
    );
}

void handleParameterEntryLocked(
    uint8_t origin,
    const uint8_t *data,
    uint8_t dataLength
) {
    if (dataLength < 2) return;
    const uint8_t parameterId = data[0];
    const uint8_t chunksRemaining = data[1];
    const uint8_t *chunkData = data + 2;
    const uint8_t chunkLength = dataLength - 2;

    if (
        !waitingForParameter ||
        origin != waitingAddress ||
        parameterId != waitingParameter
    ) {
        return;
    }

    if (waitingChunk == 0) {
        assemblyParameter = parameterId;
        assemblyNextChunk = 0;
        assemblyLength = 0;
    }

    if (
        assemblyParameter != parameterId ||
        waitingChunk != assemblyNextChunk ||
        assemblyLength + chunkLength > PARAMETER_ASSEMBLY_MAX
    ) {
        finishCurrentParameterLocked();
        return;
    }

    memcpy(assembly + assemblyLength, chunkData, chunkLength);
    assemblyLength += chunkLength;
    assemblyNextChunk++;
    waitingForParameter = false;
    waitingRetries = 0;

    if (chunksRemaining > 0) {
        queueReadLocked(origin, parameterId, assemblyNextChunk);
        return;
    }

    const bool wasLoaded = parameters[parameterId].valid;
    CrsfParameterSnapshot parsed;
    if (CrsfParameterCodec_parse(
        parameterId,
        assembly,
        assemblyLength,
        parsed,
        parameterOptionsScratch,
        sizeof(parameterOptionsScratch)
    )) {
        parsed.writePending = parameters[parameterId].writePending;
        if (parsed.type == CRSF_PARAMETER_TEXT_SELECTION) {
            storeParameterOptionsLocked(parameterId, parameterOptionsScratch);
        } else {
            removeParameterOptionsLocked(parameterId);
        }
        parameters[parameterId] = parsed;
        if (!wasLoaded) managerStatus.parametersLoaded++;
    }
    if (writeConfirmationPending && writeConfirmationParameter == parameterId) {
        parameters[parameterId].writePending = false;
        writeConfirmationPending = false;
    }
    finishCurrentParameterLocked();
}

}  // namespace

bool CrsfDeviceManager_begin() {
    stateMutex = xSemaphoreCreateMutex();
    if (stateMutex == nullptr) return false;

    memset(devices, 0, sizeof(devices));
    clearParametersLocked();
    managerStatus = CrsfDeviceManagerStatus();
    pending = PendingRequest();
    nextElrsStatusPollMs = 0;
    elrsStatusPollInitialized = false;
    DEBUG_PRINTLN("[SYSTEM] CRSF device manager ready");
    return true;
}

void CrsfDeviceManager_requestScan() {
    if (stateMutex == nullptr) return;
    if (xSemaphoreTake(
            stateMutex,
            pdMS_TO_TICKS(STATE_MUTEX_TIMEOUT_MS)) != pdTRUE) return;

    memset(devices, 0, sizeof(devices));
    managerStatus.deviceCount = 0;
    clearParametersLocked();
    managerStatus.scanning = true;
    scanStartedMs = millis();
    pending = PendingRequest();
    pending.kind = PENDING_PING;
    pending.destination = CRSF_ADDRESS_BROADCAST;

    xSemaphoreGive(stateMutex);
}

bool CrsfDeviceManager_requestDeviceProbe(uint8_t deviceAddress) {
    if (stateMutex == nullptr || deviceAddress == 0) return false;
    if (xSemaphoreTake(
            stateMutex,
            pdMS_TO_TICKS(STATE_MUTEX_TIMEOUT_MS)) != pdTRUE) return false;

    const bool busy = pending.kind != PENDING_NONE || waitingForParameter ||
        managerStatus.loadingParameters || writeConfirmationPending;
    if (!busy) {
        pending = PendingRequest();
        pending.kind = PENDING_PING;
        pending.destination = deviceAddress;
    }

    xSemaphoreGive(stateMutex);
    return !busy;
}

bool CrsfDeviceManager_requestParameterLoad(uint8_t deviceAddress) {
    if (stateMutex == nullptr) return false;
    if (xSemaphoreTake(
            stateMutex,
            pdMS_TO_TICKS(STATE_MUTEX_TIMEOUT_MS)) != pdTRUE) return false;

    uint8_t total = 0;
    for (uint8_t index = 0; index < CRSF_DEVICE_CACHE_MAX; index++) {
        if (devices[index].valid && devices[index].address == deviceAddress) {
            total = devices[index].parameterCount;
            break;
        }
    }

    clearParametersLocked();
    if (total == 0) {
        xSemaphoreGive(stateMutex);
        return false;
    }

    managerStatus.activeDeviceAddress = deviceAddress;
    managerStatus.parametersExpected = total;
    managerStatus.parametersTruncated = total > CRSF_PARAMETER_CACHE_MAX;
    parameterLoadLimit = total > CRSF_PARAMETER_CACHE_MAX
        ? CRSF_PARAMETER_CACHE_MAX
        : total;
    managerStatus.loadingParameters = true;
    nextParameterToLoad = 1;
    pending = PendingRequest();
    queueNextParameterLocked();

    xSemaphoreGive(stateMutex);
    return true;
}

bool CrsfDeviceManager_requestWriteInt(uint8_t parameterId, int32_t value) {
    if (stateMutex == nullptr) return false;
    if (xSemaphoreTake(
            stateMutex,
            pdMS_TO_TICKS(STATE_MUTEX_TIMEOUT_MS)) != pdTRUE) return false;

    if (
        parameterId == 0 ||
        parameterId > CRSF_PARAMETER_CACHE_MAX ||
        !parameters[parameterId].valid ||
        parameters[parameterId].hidden ||
        managerStatus.loadingParameters ||
        writeConfirmationPending ||
        pending.kind != PENDING_NONE ||
        waitingForParameter
    ) {
        xSemaphoreGive(stateMutex);
        return false;
    }

    CrsfParameterSnapshot &parameter = parameters[parameterId];
    if (value < parameter.minimum || value > parameter.maximum) {
        xSemaphoreGive(stateMutex);
        return false;
    }

    uint8_t dataLength = 0;
    switch (parameter.type) {
        case CRSF_PARAMETER_UINT8:
        case CRSF_PARAMETER_INT8:
        case CRSF_PARAMETER_TEXT_SELECTION:
            dataLength = 1;
            pending.data[0] = value & 0xFF;
            break;
        case CRSF_PARAMETER_UINT16:
        case CRSF_PARAMETER_INT16:
            dataLength = 2;
            pending.data[0] = (value >> 8) & 0xFF;
            pending.data[1] = value & 0xFF;
            break;
        case CRSF_PARAMETER_UINT32:
        case CRSF_PARAMETER_INT32:
        case CRSF_PARAMETER_FLOAT:
            dataLength = 4;
            pending.data[0] = (value >> 24) & 0xFF;
            pending.data[1] = (value >> 16) & 0xFF;
            pending.data[2] = (value >> 8) & 0xFF;
            pending.data[3] = value & 0xFF;
            break;
        default:
            xSemaphoreGive(stateMutex);
            return false;
    }

    pending.kind = PENDING_WRITE;
    pending.destination = managerStatus.activeDeviceAddress;
    pending.parameterId = parameterId;
    pending.dataLength = dataLength;
    parameter.writePending = true;

    xSemaphoreGive(stateMutex);
    return true;
}

bool CrsfDeviceManager_requestCommandStep(uint8_t parameterId, uint8_t step) {
    if (stateMutex == nullptr) return false;
    if (xSemaphoreTake(
            stateMutex,
            pdMS_TO_TICKS(STATE_MUTEX_TIMEOUT_MS)) != pdTRUE) return false;

    const bool validStep = step == 1 || step == 4 || step == 5 || step == 6;
    if (
        parameterId == 0 ||
        parameterId > CRSF_PARAMETER_CACHE_MAX ||
        !parameters[parameterId].valid ||
        parameters[parameterId].hidden ||
        parameters[parameterId].type != CRSF_PARAMETER_COMMAND ||
        !validStep ||
        managerStatus.loadingParameters ||
        writeConfirmationPending ||
        pending.kind != PENDING_NONE ||
        waitingForParameter
    ) {
        xSemaphoreGive(stateMutex);
        return false;
    }

    pending.kind = PENDING_COMMAND;
    pending.destination = managerStatus.activeDeviceAddress;
    pending.parameterId = parameterId;
    pending.data[0] = step;
    pending.dataLength = 1;
    xSemaphoreGive(stateMutex);
    return true;
}

bool CrsfDeviceManager_getStatus(CrsfDeviceManagerStatus &out) {
    if (stateMutex == nullptr) return false;
    if (xSemaphoreTake(stateMutex, 0) != pdTRUE) return false;
    out = managerStatus;
    xSemaphoreGive(stateMutex);
    return true;
}

bool CrsfDeviceManager_getDevice(uint8_t index, CrsfDeviceSnapshot &out) {
    if (stateMutex == nullptr || index >= CRSF_DEVICE_CACHE_MAX) return false;
    if (xSemaphoreTake(stateMutex, 0) != pdTRUE) return false;
    out = devices[index];
    xSemaphoreGive(stateMutex);
    return out.valid;
}

bool CrsfDeviceManager_getParameter(uint8_t id, CrsfParameterSnapshot &out) {
    if (stateMutex == nullptr || id > CRSF_PARAMETER_CACHE_MAX) return false;
    if (xSemaphoreTake(stateMutex, 0) != pdTRUE) return false;
    out = parameters[id];
    xSemaphoreGive(stateMutex);
    return out.valid;
}

bool CrsfDeviceManager_getParameterOptions(
    uint8_t id,
    char *out,
    size_t outSize
) {
    if (
        stateMutex == nullptr || id == 0 || id > CRSF_PARAMETER_CACHE_MAX ||
        out == nullptr || outSize == 0
    ) {
        return false;
    }
    if (xSemaphoreTake(stateMutex, 0) != pdTRUE) return false;
    const uint16_t storedLength = parameterOptionsLength[id];
    if (storedLength == 0) {
        out[0] = '\0';
        xSemaphoreGive(stateMutex);
        return false;
    }
    const size_t copyLength = storedLength < outSize
        ? storedLength
        : outSize;
    memcpy(out, parameterOptionsPool + parameterOptionsOffset[id], copyLength);
    out[copyLength - 1] = '\0';
    xSemaphoreGive(stateMutex);
    return storedLength <= outSize;
}

bool CrsfDeviceManager_serviceTx(uint32_t nowMs) {
    if (stateMutex == nullptr) return false;
    if (xSemaphoreTake(stateMutex, 0) != pdTRUE) return false;

    // Send one channel frame before the optional ELRS status probe.
    if (!elrsStatusPollInitialized) {
        nextElrsStatusPollMs = nowMs + CRSF_MODULE_STATUS_POLL_MS;
        elrsStatusPollInitialized = true;
    }

    if (managerStatus.scanning && nowMs - scanStartedMs >= SCAN_WINDOW_MS) {
        managerStatus.scanning = false;
    }

    if (
        waitingForParameter &&
        nowMs - waitingStartedMs >= REQUEST_TIMEOUT_MS
    ) {
        waitingForParameter = false;
        managerStatus.requestTimeouts++;
        if (waitingRetries < 1) {
            waitingRetries++;
            queueReadLocked(waitingAddress, waitingParameter, waitingChunk);
        } else {
            waitingRetries = 0;
            if (
                writeConfirmationPending &&
                waitingParameter == writeConfirmationParameter
            ) {
                parameters[writeConfirmationParameter].writePending = false;
                writeConfirmationPending = false;
            } else {
                nextParameterToLoad++;
                queueNextParameterLocked();
            }
        }
    }

    if (
        writeConfirmationPending &&
        !waitingForParameter &&
        pending.kind == PENDING_NONE &&
        timeReached(nowMs, writeConfirmationAtMs)
    ) {
        queueReadLocked(
            managerStatus.activeDeviceAddress,
            writeConfirmationParameter,
            0
        );
    }

    // Poll ELRS status only when the management queue is idle.
    if (
        pending.kind == PENDING_NONE &&
        !waitingForParameter &&
        !managerStatus.loadingParameters &&
        !writeConfirmationPending &&
        timeReached(nowMs, nextElrsStatusPollMs) &&
        timeReached(nowMs, nextManagementTxMs)
    ) {
        pending.kind = PENDING_ELRS_STATUS;
        pending.destination = CRSF_ADDRESS_CRSF_TRANSMITTER;
        pending.data[0] = 0x00;
        pending.dataLength = 1;
        nextElrsStatusPollMs = nowMs + CRSF_MODULE_STATUS_POLL_MS;
    }

    if (
        pending.kind == PENDING_NONE ||
        !timeReached(nowMs, nextManagementTxMs)
    ) {
        xSemaphoreGive(stateMutex);
        return false;
    }

    const PendingRequest request = pending;
    pending = PendingRequest();
    nextManagementTxMs = nowMs + MANAGEMENT_GAP_MS;

    uint8_t frameType = 0;
    uint8_t data[6];
    uint8_t dataLength = 0;

    if (request.kind == PENDING_PING) {
        frameType = CRSF_TYPE_DEVICE_PING;
    } else if (request.kind == PENDING_READ) {
        frameType = CRSF_TYPE_PARAMETER_READ;
        data[0] = request.parameterId;
        data[1] = request.chunk;
        dataLength = 2;
        waitingForParameter = true;
        waitingAddress = request.destination;
        waitingParameter = request.parameterId;
        waitingChunk = request.chunk;
        waitingStartedMs = nowMs;
    } else if (request.kind == PENDING_WRITE) {
        frameType = CRSF_TYPE_PARAMETER_WRITE;
        data[0] = request.parameterId;
        memcpy(data + 1, request.data, request.dataLength);
        dataLength = request.dataLength + 1;
        writeConfirmationPending = true;
        writeConfirmationParameter = request.parameterId;
        writeConfirmationAtMs = nowMs + WRITE_CONFIRM_DELAY_MS;
    } else if (request.kind == PENDING_COMMAND) {
        frameType = CRSF_TYPE_PARAMETER_WRITE;
        data[0] = request.parameterId;
        data[1] = request.data[0];
        dataLength = 2;
    } else if (request.kind == PENDING_ELRS_STATUS) {
        frameType = CRSF_TYPE_PARAMETER_WRITE;
        data[0] = 0x00;
        dataLength = 1;
    }

    xSemaphoreGive(stateMutex);

    if (frameType == 0) return false;
    CrsfProtocol_sendExtendedFrame(
        frameType,
        request.destination,
        CRSF_ADDRESS_RADIO_TRANSMITTER,
        data,
        dataLength
    );
    return true;
}

void CrsfDeviceManager_handleExtendedFrame(
    uint8_t frameType,
    const uint8_t *payload,
    uint8_t payloadLength
) {
    if (stateMutex == nullptr || payload == nullptr || payloadLength < 2) return;
    if (xSemaphoreTake(stateMutex, 0) != pdTRUE) return;

    const uint8_t destination = payload[0];
    const uint8_t origin = payload[1];
    if (
        destination != CRSF_ADDRESS_RADIO_TRANSMITTER &&
        destination != CRSF_ADDRESS_BROADCAST
    ) {
        xSemaphoreGive(stateMutex);
        return;
    }

    managerStatus.validExtendedFrames++;
    const uint8_t *data = payload + 2;
    const uint8_t dataLength = payloadLength - 2;

    if (frameType == CRSF_TYPE_DEVICE_INFO) {
        handleDeviceInfoLocked(origin, data, dataLength);
    } else if (frameType == CRSF_TYPE_PARAMETER_ENTRY) {
        handleParameterEntryLocked(origin, data, dataLength);
    }

    xSemaphoreGive(stateMutex);
}
