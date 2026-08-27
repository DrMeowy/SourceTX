#ifndef RECEIVER_IDENTITY_MANAGER_H
#define RECEIVER_IDENTITY_MANAGER_H

#include <Arduino.h>

struct ReceiverIdentitySnapshot {
    bool linkOnline = false;
    bool probeActive = false;
    bool fresh = false;
    bool valid = false;
    bool unsupported = false;
    bool multipleReceivers = false;
    uint8_t probeAttempts = 0;
    char deviceName[28] = {0};
    uint32_t serialNumber = 0;
    uint32_t hardwareId = 0;
    uint32_t firmwareId = 0;
    uint32_t observedAtMs = 0;
    // ExpressLRS receivers may expose a logical Model Match ID even when
    // their CRSF serial field is the generic literal "ELRS".
    bool modelMatchValid = false;
    uint8_t modelMatchId = 255;
};

bool ReceiverIdentityManager_begin();

// Starts a new connection-scoped probe. Any identity seen before this call is
// rejected so reconnects cannot reuse a stale receiver.
void ReceiverIdentityManager_startProbe();
void ReceiverIdentityManager_cancelProbe();
void ReceiverIdentityManager_update(bool linkOnline);
bool ReceiverIdentityManager_snapshot(ReceiverIdentitySnapshot &out);

#endif
