#ifndef RECEIVER_PROFILE_BINDING_STORE_H
#define RECEIVER_PROFILE_BINDING_STORE_H

#include <Arduino.h>

#include "Config.h"

struct ReceiverModelBinding {
    // Serial is preferred when the receiver provides a real physical ID. ExpressLRS receivers commonly report
    // the generic literal "ELRS", so those records use modelMatchId instead.
    uint8_t identityType = 0;
    uint32_t receiverSerial = 0;
    uint32_t receiverHardwareId = 0;
    uint8_t modelMatchId = 255;
    uint8_t modelIndex = 0;
    bool enabled = false;
};

constexpr uint8_t RECEIVER_BINDING_ID_SERIAL = 0;
constexpr uint8_t RECEIVER_BINDING_ID_MODEL_MATCH = 1;
constexpr uint8_t RECEIVER_MODEL_MATCH_DISABLED = 255;
// ExpressLRS exposes Model Match/Receiver IDs in the 0..63 range.  Zero is
// the default profile, so automatic assignments use 1..63.
constexpr uint8_t RECEIVER_MODEL_MATCH_MAX_ID = 63;

enum ReceiverBindingLookup : uint8_t {
    RECEIVER_BINDING_NOT_FOUND = 0,
    RECEIVER_BINDING_FOUND,
    RECEIVER_BINDING_HARDWARE_CONFLICT
};

bool ReceiverProfileBindingStore_begin();
ReceiverBindingLookup ReceiverProfileBindingStore_findReceiver(
    uint32_t receiverSerial,
    uint32_t receiverHardwareId,
    ReceiverModelBinding &out
);
ReceiverBindingLookup ReceiverProfileBindingStore_findModelMatch(
    uint8_t modelMatchId,
    ReceiverModelBinding &out
);
bool ReceiverProfileBindingStore_findModel(
    uint8_t modelIndex,
    ReceiverModelBinding &out
);

// A model has one receiver association. replaceModelBinding must be true when
// replacing another receiver already assigned to that model.
bool ReceiverProfileBindingStore_assign(
    uint32_t receiverSerial,
    uint32_t receiverHardwareId,
    uint8_t modelIndex,
    bool replaceModelBinding
);
bool ReceiverProfileBindingStore_assignModelMatch(
    uint8_t modelMatchId,
    uint8_t modelIndex,
    bool replaceModelBinding
);
bool ReceiverProfileBindingStore_nextModelMatchId(uint8_t &out);
bool ReceiverProfileBindingStore_removeReceiver(uint32_t receiverSerial);
bool ReceiverProfileBindingStore_onModelDeleted(uint8_t deletedModelIndex);
// Removes only the association owned by this slot. Unlike deletion, later
// model indices are not compacted; used when an import replaces a slot.
bool ReceiverProfileBindingStore_onModelReplaced(uint8_t modelIndex);
bool ReceiverProfileBindingStore_applyModelDeletion(
    uint8_t deletedModelIndex,
    uint32_t transactionId
);
bool ReceiverProfileBindingStore_clear();
uint8_t ReceiverProfileBindingStore_count();

#endif
