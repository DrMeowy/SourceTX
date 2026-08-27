#include "ModelDeleteTransaction.h"

bool ModelDeleteTransaction_valid(const ModelDeleteJournal &journal) {
    return journal.transactionId != 0 &&
        journal.previousCount >= 2 &&
        journal.previousCount <= MODEL_DELETE_MAX_MODELS &&
        journal.deletedIndex >= 1 &&
        journal.deletedIndex <= journal.previousCount &&
        journal.correctedActiveIndex >= 1 &&
        journal.correctedActiveIndex < journal.previousCount &&
        journal.nextModelDestination >= journal.deletedIndex &&
        journal.nextModelDestination <= journal.previousCount &&
        journal.phase >= MODEL_DELETE_MOVE_MODELS &&
        journal.phase <= MODEL_DELETE_COMPLETE;
}

ModelDeleteAction ModelDeleteTransaction_next(
    const ModelDeleteJournal &journal
) {
    ModelDeleteAction action;
    if (!ModelDeleteTransaction_valid(journal)) return action;

    switch (journal.phase) {
        case MODEL_DELETE_MOVE_MODELS:
            if (journal.nextModelDestination < journal.previousCount) {
                action.kind = MODEL_DELETE_ACTION_MOVE_MODEL;
                action.destinationIndex = journal.nextModelDestination;
                action.sourceIndex = journal.nextModelDestination + 1;
            } else action.kind = MODEL_DELETE_ACTION_SAVE_ACTIVE;
            break;
        case MODEL_DELETE_SAVE_ACTIVE:
            action.kind = MODEL_DELETE_ACTION_SAVE_ACTIVE;
            break;
        case MODEL_DELETE_UPDATE_BINDINGS:
            action.kind = MODEL_DELETE_ACTION_UPDATE_BINDINGS;
            break;
        case MODEL_DELETE_UPDATE_GPS:
            action.kind = MODEL_DELETE_ACTION_UPDATE_GPS;
            break;
        case MODEL_DELETE_UPDATE_TOUCH:
            action.kind = MODEL_DELETE_ACTION_UPDATE_TOUCH;
            break;
        case MODEL_DELETE_SAVE_CATALOG:
            action.kind = MODEL_DELETE_ACTION_SAVE_CATALOG;
            break;
        case MODEL_DELETE_REMOVE_TAIL:
            action.kind = MODEL_DELETE_ACTION_REMOVE_TAIL;
            break;
        case MODEL_DELETE_COMPLETE:
            action.kind = MODEL_DELETE_ACTION_COMPLETE;
            break;
    }
    return action;
}

bool ModelDeleteTransaction_complete(
    ModelDeleteJournal &journal,
    const ModelDeleteAction &completed
) {
    if (!ModelDeleteTransaction_valid(journal)) return false;
    const ModelDeleteAction expected = ModelDeleteTransaction_next(journal);
    if (expected.kind != completed.kind ||
        expected.sourceIndex != completed.sourceIndex ||
        expected.destinationIndex != completed.destinationIndex) return false;

    if (completed.kind == MODEL_DELETE_ACTION_MOVE_MODEL) {
        journal.nextModelDestination++;
        if (journal.nextModelDestination >= journal.previousCount) {
            journal.phase = MODEL_DELETE_SAVE_ACTIVE;
        }
        return true;
    }

    switch (completed.kind) {
        case MODEL_DELETE_ACTION_SAVE_ACTIVE:
            journal.phase = MODEL_DELETE_UPDATE_BINDINGS;
            break;
        case MODEL_DELETE_ACTION_UPDATE_BINDINGS:
            journal.phase = MODEL_DELETE_UPDATE_GPS;
            break;
        case MODEL_DELETE_ACTION_UPDATE_GPS:
            journal.phase = MODEL_DELETE_UPDATE_TOUCH;
            break;
        case MODEL_DELETE_ACTION_UPDATE_TOUCH:
            journal.phase = MODEL_DELETE_SAVE_CATALOG;
            break;
        case MODEL_DELETE_ACTION_SAVE_CATALOG:
            journal.phase = MODEL_DELETE_REMOVE_TAIL;
            break;
        case MODEL_DELETE_ACTION_REMOVE_TAIL:
            journal.phase = MODEL_DELETE_COMPLETE;
            break;
        case MODEL_DELETE_ACTION_COMPLETE:
            break;
        default:
            return false;
    }
    return true;
}
