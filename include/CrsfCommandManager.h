#ifndef CRSF_COMMAND_MANAGER_H
#define CRSF_COMMAND_MANAGER_H

#include <Arduino.h>

enum CrsfCommandStep : uint8_t {
    CRSF_COMMAND_IDLE = 0,
    CRSF_COMMAND_CLICK = 1,
    CRSF_COMMAND_EXECUTING = 2,
    CRSF_COMMAND_ASK_CONFIRM = 3,
    CRSF_COMMAND_CONFIRMED = 4,
    CRSF_COMMAND_CANCEL = 5,
    CRSF_COMMAND_QUERY = 6
};

struct CrsfCommandSnapshot {
    bool active = false;
    bool awaitingResponse = false;
    bool timedOut = false;
    uint8_t parameterId = 0;
    uint8_t status = CRSF_COMMAND_IDLE;
    uint8_t timeout10Ms = 0;
    char info[40] = {0};
    uint32_t lastUpdateMs = 0;
};

bool CrsfCommandManager_begin();
void CrsfCommandManager_prepare(uint8_t parameterId);
bool CrsfCommandManager_request(uint8_t parameterId, uint8_t step);
bool CrsfCommandManager_getSnapshot(CrsfCommandSnapshot &out);

// Core-0 lifecycle. This only queues work into CrsfDeviceManager; UART writes
// remain exclusively inside the existing CRSF task.
void CrsfCommandManager_service(uint32_t nowMs);
void CrsfCommandManager_handleExtendedFrame(
    uint8_t frameType,
    const uint8_t *payload,
    uint8_t payloadLength
);

#endif
