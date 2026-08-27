#include "CrsfCommandManager.h"

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <string.h>

#include "CrsfDeviceManager.h"
#include "CrsfParameterCodec.h"
#include "CrsfProtocol.h"

namespace {

constexpr uint32_t RESPONSE_TIMEOUT_MS = 700;
constexpr uint16_t ASSEMBLY_MAX = 256;
constexpr uint32_t MUTEX_TIMEOUT_MS = 20;

SemaphoreHandle_t commandMutex = nullptr;
CrsfCommandSnapshot commandState;
uint8_t expectedAddress = 0;
uint32_t responseDeadlineMs = 0;
uint32_t queryDueMs = 0;
bool continuingChunks = false;
uint16_t assemblyLength = 0;
uint8_t assembly[ASSEMBLY_MAX];

bool timeReached(uint32_t nowMs, uint32_t deadlineMs) {
    return (int32_t)(nowMs - deadlineMs) >= 0;
}

uint32_t pollDelayMs(uint8_t timeout10Ms) {
    uint32_t delayMs = (uint32_t)timeout10Ms * 10U;
    if (delayMs < 100) delayMs = 100;
    if (delayMs > 5000) delayMs = 5000;
    return delayMs;
}

void copyInfo(const char *source) {
    strncpy(commandState.info, source == nullptr ? "" : source, sizeof(commandState.info) - 1);
    commandState.info[sizeof(commandState.info) - 1] = '\0';
}

}  // namespace

bool CrsfCommandManager_begin() {
    commandMutex = xSemaphoreCreateMutex();
    if (commandMutex == nullptr) return false;
    commandState = CrsfCommandSnapshot();
    return true;
}

void CrsfCommandManager_prepare(uint8_t parameterId) {
    if (commandMutex == nullptr) return;
    if (xSemaphoreTake(
            commandMutex,
            pdMS_TO_TICKS(MUTEX_TIMEOUT_MS)) != pdTRUE) return;

    commandState = CrsfCommandSnapshot();
    commandState.active = true;
    commandState.parameterId = parameterId;
    CrsfParameterSnapshot parameter;
    if (CrsfDeviceManager_getParameter(parameterId, parameter)) {
        commandState.status = parameter.commandStatus;
        commandState.timeout10Ms = parameter.commandTimeout10Ms;
        copyInfo(parameter.valueText);
    }
    CrsfDeviceManagerStatus status;
    if (CrsfDeviceManager_getStatus(status)) {
        expectedAddress = status.activeDeviceAddress;
    }
    responseDeadlineMs = 0;
    queryDueMs = 0;
    continuingChunks = false;
    assemblyLength = 0;
    xSemaphoreGive(commandMutex);
}

bool CrsfCommandManager_request(uint8_t parameterId, uint8_t step) {
    if (commandMutex == nullptr) return false;
    if (xSemaphoreTake(
            commandMutex,
            pdMS_TO_TICKS(MUTEX_TIMEOUT_MS)) != pdTRUE) return false;

    commandState.active = true;
    commandState.parameterId = parameterId;
    commandState.awaitingResponse = true;
    commandState.timedOut = false;
    responseDeadlineMs = millis() + RESPONSE_TIMEOUT_MS;
    queryDueMs = 0;
    continuingChunks = false;
    assemblyLength = 0;
    xSemaphoreGive(commandMutex);

    // Arm response tracking before the request reaches core 0.
    if (CrsfDeviceManager_requestCommandStep(parameterId, step)) return true;

    if (xSemaphoreTake(
            commandMutex,
            pdMS_TO_TICKS(MUTEX_TIMEOUT_MS)) == pdTRUE) {
        commandState.awaitingResponse = false;
        responseDeadlineMs = 0;
        xSemaphoreGive(commandMutex);
    }
    return false;
}

bool CrsfCommandManager_getSnapshot(CrsfCommandSnapshot &out) {
    if (commandMutex == nullptr) return false;
    if (xSemaphoreTake(commandMutex, 0) != pdTRUE) return false;
    out = commandState;
    xSemaphoreGive(commandMutex);
    return true;
}

void CrsfCommandManager_service(uint32_t nowMs) {
    if (commandMutex == nullptr) return;

    uint8_t queryParameter = 0;
    if (xSemaphoreTake(commandMutex, 0) != pdTRUE) return;
    if (
        commandState.awaitingResponse &&
        responseDeadlineMs != 0 &&
        timeReached(nowMs, responseDeadlineMs)
    ) {
        commandState.awaitingResponse = false;
        commandState.timedOut = true;
        copyInfo("NO RESPONSE FROM MODULE");
        queryDueMs = 0;
        continuingChunks = false;
        assemblyLength = 0;
    } else if (
        !commandState.awaitingResponse &&
        queryDueMs != 0 &&
        timeReached(nowMs, queryDueMs)
    ) {
        queryParameter = commandState.parameterId;
        commandState.awaitingResponse = true;
        commandState.timedOut = false;
        responseDeadlineMs = nowMs + RESPONSE_TIMEOUT_MS;
        queryDueMs = 0;
    }
    xSemaphoreGive(commandMutex);

    if (queryParameter == 0) return;
    if (CrsfDeviceManager_requestCommandStep(queryParameter, CRSF_COMMAND_QUERY)) {
        return;
    }

    // Transport was temporarily occupied. Disarm the response timeout and
    // retry the harmless QUERY later; CLICK/CONFIRM are never auto-repeated.
    if (xSemaphoreTake(commandMutex, 0) != pdTRUE) return;
    commandState.awaitingResponse = false;
    responseDeadlineMs = 0;
    queryDueMs = nowMs + 24;
    xSemaphoreGive(commandMutex);
}

void CrsfCommandManager_handleExtendedFrame(
    uint8_t frameType,
    const uint8_t *payload,
    uint8_t payloadLength
) {
    if (
        commandMutex == nullptr ||
        frameType != CRSF_TYPE_PARAMETER_ENTRY ||
        payload == nullptr ||
        payloadLength < 4
    ) {
        return;
    }
    if (xSemaphoreTake(commandMutex, 0) != pdTRUE) return;

    const uint8_t destination = payload[0];
    const uint8_t origin = payload[1];
    const uint8_t parameterId = payload[2];
    const uint8_t chunksRemaining = payload[3];
    if (
        !commandState.active ||
        !commandState.awaitingResponse ||
        destination != CRSF_ADDRESS_RADIO_TRANSMITTER ||
        origin != expectedAddress ||
        parameterId != commandState.parameterId
    ) {
        xSemaphoreGive(commandMutex);
        return;
    }

    const uint8_t *chunk = payload + 4;
    const uint8_t chunkLength = payloadLength - 4;
    if (!continuingChunks) assemblyLength = 0;
    if (assemblyLength + chunkLength > ASSEMBLY_MAX) {
        commandState.awaitingResponse = false;
        commandState.timedOut = true;
        copyInfo("COMMAND RESPONSE TOO LARGE");
        continuingChunks = false;
        assemblyLength = 0;
        xSemaphoreGive(commandMutex);
        return;
    }

    memcpy(assembly + assemblyLength, chunk, chunkLength);
    assemblyLength += chunkLength;
    commandState.awaitingResponse = false;
    responseDeadlineMs = 0;
    commandState.lastUpdateMs = millis();

    if (chunksRemaining > 0) {
        continuingChunks = true;
        queryDueMs = commandState.lastUpdateMs;
        xSemaphoreGive(commandMutex);
        return;
    }

    CrsfParameterSnapshot parsed;
    if (
        CrsfParameterCodec_parse(
            parameterId,
            assembly,
            assemblyLength,
            parsed
        ) &&
        parsed.type == CRSF_PARAMETER_COMMAND
    ) {
        commandState.status = parsed.commandStatus;
        commandState.timeout10Ms = parsed.commandTimeout10Ms;
        commandState.timedOut = false;
        copyInfo(parsed.valueText);
        if (
            parsed.commandStatus == CRSF_COMMAND_EXECUTING ||
            parsed.commandStatus == CRSF_COMMAND_CONFIRMED
        ) {
            queryDueMs = commandState.lastUpdateMs +
                pollDelayMs(parsed.commandTimeout10Ms);
        } else {
            queryDueMs = 0;
        }
    } else {
        commandState.timedOut = true;
        copyInfo("INVALID COMMAND RESPONSE");
        queryDueMs = 0;
    }

    continuingChunks = false;
    assemblyLength = 0;
    xSemaphoreGive(commandMutex);
}
