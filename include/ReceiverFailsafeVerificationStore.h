#ifndef RECEIVER_FAILSAFE_VERIFICATION_STORE_H
#define RECEIVER_FAILSAFE_VERIFICATION_STORE_H

#include <stdint.h>

#include "Types.h"

enum ReceiverFailsafeIdentityType : uint8_t {
    RECEIVER_FAILSAFE_ID_NONE = 0,
    RECEIVER_FAILSAFE_ID_SERIAL,
    RECEIVER_FAILSAFE_ID_MODEL_MATCH
};

struct ReceiverFailsafeIdentity {
    ReceiverFailsafeIdentityType type = RECEIVER_FAILSAFE_ID_NONE;
    uint32_t serialNumber = 0;
    uint32_t hardwareId = 0;
    uint8_t modelMatchId = 255;
};

uint32_t ReceiverFailsafeVerificationStore_configHash(
    const FailsafeConfig &failsafe
);
bool ReceiverFailsafeVerificationStore_save(
    uint8_t modelIndex,
    const ReceiverFailsafeIdentity &identity,
    uint32_t configurationHash
);
bool ReceiverFailsafeVerificationStore_matches(
    uint8_t modelIndex,
    const ReceiverFailsafeIdentity &identity,
    uint32_t configurationHash
);
bool ReceiverFailsafeVerificationStore_invalidate(uint8_t modelIndex);

// Model deletion compacts slots, invalidating all receipts.
bool ReceiverFailsafeVerificationStore_clear();

#endif
