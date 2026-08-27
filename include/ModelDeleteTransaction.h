#ifndef MODEL_DELETE_TRANSACTION_H
#define MODEL_DELETE_TRANSACTION_H

#include <stdint.h>

#include "Config.h"

constexpr uint8_t MODEL_DELETE_MAX_MODELS = MODEL_COUNT_MAX;

enum ModelDeletePhase : uint8_t {
    MODEL_DELETE_MOVE_MODELS = 0,
    MODEL_DELETE_SAVE_ACTIVE,
    MODEL_DELETE_UPDATE_BINDINGS,
    MODEL_DELETE_UPDATE_GPS,
    MODEL_DELETE_UPDATE_TOUCH,
    MODEL_DELETE_SAVE_CATALOG,
    MODEL_DELETE_REMOVE_TAIL,
    MODEL_DELETE_COMPLETE
};

struct ModelDeleteJournal {
    uint32_t transactionId = 0;
    uint8_t deletedIndex = 0;
    uint8_t previousCount = 0;
    uint8_t nextModelDestination = 0;
    uint8_t correctedActiveIndex = 0;
    ModelDeletePhase phase = MODEL_DELETE_MOVE_MODELS;
};

enum ModelDeleteActionKind : uint8_t {
    MODEL_DELETE_ACTION_INVALID = 0,
    MODEL_DELETE_ACTION_MOVE_MODEL,
    MODEL_DELETE_ACTION_SAVE_ACTIVE,
    MODEL_DELETE_ACTION_UPDATE_BINDINGS,
    MODEL_DELETE_ACTION_UPDATE_GPS,
    MODEL_DELETE_ACTION_UPDATE_TOUCH,
    MODEL_DELETE_ACTION_SAVE_CATALOG,
    MODEL_DELETE_ACTION_REMOVE_TAIL,
    MODEL_DELETE_ACTION_COMPLETE
};

struct ModelDeleteAction {
    ModelDeleteActionKind kind = MODEL_DELETE_ACTION_INVALID;
    uint8_t sourceIndex = 0;
    uint8_t destinationIndex = 0;
};

bool ModelDeleteTransaction_valid(const ModelDeleteJournal &journal);
ModelDeleteAction ModelDeleteTransaction_next(
    const ModelDeleteJournal &journal
);
bool ModelDeleteTransaction_complete(
    ModelDeleteJournal &journal,
    const ModelDeleteAction &completed
);

#endif
