#ifndef RECEIVER_MODEL_MATCH_MANAGER_H
#define RECEIVER_MODEL_MATCH_MANAGER_H

#include <Arduino.h>

enum ReceiverModelMatchState : uint8_t {
    RECEIVER_MM_IDLE = 0,
    RECEIVER_MM_PROBING_RECEIVER,
    RECEIVER_MM_LOADING_RECEIVER,
    RECEIVER_MM_READY,
    RECEIVER_MM_PROBING_MODULE,
    RECEIVER_MM_LOADING_MODULE,
    RECEIVER_MM_WRITING_MATCH_OFF,
    RECEIVER_MM_WAITING_MATCH_OFF,
    RECEIVER_MM_WRITING_RECEIVER_ID,
    RECEIVER_MM_WAITING_RECEIVER_ID,
    RECEIVER_MM_WRITING_MATCH_ON,
    RECEIVER_MM_WAITING_MATCH_ON,
    RECEIVER_MM_VERIFYING_RECEIVER,
    RECEIVER_MM_SUCCESS,
    RECEIVER_MM_FAILED
};

struct ReceiverModelMatchSnapshot {
    ReceiverModelMatchState state = RECEIVER_MM_IDLE;
    bool active = false;
    bool supported = false;
    bool receiverIdValid = false;
    bool moduleReady = false;
    bool modelMatchEnabled = false;
    bool operationSucceeded = false;
    bool operationFailed = false;
    uint8_t receiverId = 255;
    uint8_t moduleReceiverId = 255;
    uint8_t targetId = 255;
    uint32_t updatedAtMs = 0;
};

bool ReceiverModelMatchManager_begin();
void ReceiverModelMatchManager_startProbe();
void ReceiverModelMatchManager_cancel();
void ReceiverModelMatchManager_update(bool linkOnline);
bool ReceiverModelMatchManager_requestConfigure(uint8_t modelMatchId);
bool ReceiverModelMatchManager_requestVerify(uint8_t modelMatchId);
bool ReceiverModelMatchManager_snapshot(ReceiverModelMatchSnapshot &out);

#endif
