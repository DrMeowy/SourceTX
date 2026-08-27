#ifndef RECEIVER_MATCH_CONTROLLER_H
#define RECEIVER_MATCH_CONTROLLER_H

#include <Arduino.h>

#include "ReceiverIdentityManager.h"
#include "ReceiverModelMatchManager.h"

enum ReceiverMatchState : uint8_t {
    RECEIVER_MATCH_WAITING_FOR_LINK = 0,
    RECEIVER_MATCH_LINK_STABLE,
    RECEIVER_MATCH_PROBE_REQUESTED,
    RECEIVER_MATCH_WAITING_FOR_IDENTITY,
    RECEIVER_MATCH_KNOWN_CONFIRMATION,
    RECEIVER_MATCH_UNKNOWN_ACTION,
    RECEIVER_MATCH_ASSIGN_EXISTING,
    RECEIVER_MATCH_CREATE_MODEL,
    RECEIVER_MATCH_REASSIGN_CONFIRMATION,
    RECEIVER_MATCH_MANUAL_CONFIRMATION,
    RECEIVER_MATCH_MODEL_SELECTED,
    RECEIVER_MATCH_PREFLIGHT_REQUIRED,
    RECEIVER_MATCH_MODEL_MATCH_CONFIGURING,
    RECEIVER_MATCH_MODEL_MATCH_VERIFYING,
    RECEIVER_MATCH_READY,
    RECEIVER_MATCH_NO_IDENTITY,
    RECEIVER_MATCH_MULTIPLE_RECEIVERS,
    RECEIVER_MATCH_STALE_IDENTITY,
    RECEIVER_MATCH_IDENTITY_CONFLICT,
    RECEIVER_MATCH_USER_CANCELLED
};

struct ReceiverMatchSnapshot {
    ReceiverMatchState state = RECEIVER_MATCH_WAITING_FOR_LINK;
    bool outputInhibited = true;
    bool linkOnline = false;
    uint8_t suggestedModelIndex = 0;
    uint8_t pendingModelIndex = 0;
    ReceiverIdentitySnapshot identity;
    ReceiverModelMatchSnapshot modelMatch;
};

typedef bool (*ReceiverMatch_ActivateModelFn)(uint8_t modelIndex);
typedef void (*ReceiverMatch_OpenFlowFn)();
typedef void (*ReceiverMatch_ReturnFn)();

bool ReceiverMatchController_begin();
// Automatic receiver-to-model matching is an opt-in experimental feature.
void ReceiverMatchController_setEnabled(bool enabled);
bool ReceiverMatchController_isEnabled();
void ReceiverMatchController_setUiCallbacks(
    ReceiverMatch_ActivateModelFn activateModel,
    ReceiverMatch_OpenFlowFn openCreateModel,
    ReceiverMatch_OpenFlowFn openAssignExisting,
    ReceiverMatch_ReturnFn returnToDashboard
);
void ReceiverMatchController_update();

bool ReceiverMatchController_handleAction(int action);
bool ReceiverMatchController_handleNavigation(bool left, bool mid);
bool ReceiverMatchController_isDecisionVisible();
bool ReceiverMatchController_isOutputInhibited();
ReceiverMatchSnapshot ReceiverMatchController_snapshot();

// ModelMenu integration. Assignment selection does not activate a model until the binding conflict checks
// pass.
void ReceiverMatchController_modelAssignmentSelected(uint8_t modelIndex);
void ReceiverMatchController_modelCreationCompleted(
    uint8_t modelIndex,
    bool success
);
void ReceiverMatchController_prepareManualModelChange();
void ReceiverMatchController_manualModelActivated(uint8_t modelIndex);
void ReceiverMatchController_modelCatalogChanged();

#endif
