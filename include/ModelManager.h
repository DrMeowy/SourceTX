#ifndef MODEL_MANAGER_H
#define MODEL_MANAGER_H

#include <Arduino.h>
#include "ModelCatalog.h"
#include "Types.h"

// NVS model and transmitter settings. Core 1 owns storage access.
#define MODEL_STORAGE_VERSION 1
#define TRANSMITTER_SETTINGS_STORAGE_VERSION 16
#define ACTIVE_INDEX_STORAGE_VERSION 13
#define MODEL_CATALOG_STORAGE_VERSION 2
#define MODEL_METADATA_STORAGE_VERSION 1
#define MODEL_MANAGER_STORAGE_VERSION MODEL_STORAGE_VERSION

void ModelManager_begin();

bool ModelManager_loadModel(uint8_t index);
bool ModelManager_saveActiveModel();

ModelConfig ModelManager_createDefaultModel(uint8_t index);

// Missing or corrupt records return false and load defaults into out.
bool ModelManager_loadModelFromStorage(
    uint8_t index,
    ModelConfig &out,
    bool *outFallbackPersisted = nullptr
);

bool ModelManager_loadModelCatalog(ModelCatalog &outCatalog);

bool ModelManager_saveModelToStorage(uint8_t index, const ModelConfig &model);

// Publishes a normalized live-tuning preview without writing NVS.
bool ModelManager_previewActiveModel(uint8_t modelIndex, ModelConfig &model);

enum ActiveModelCommitPolicy : uint8_t {
    // Does not re-arm preflight.
    ACTIVE_MODEL_COMMIT_LIVE_TUNING = 0,
    // Holds output until Core 0 applies the update and preflight is re-armed.
    ACTIVE_MODEL_COMMIT_REQUIRE_PREFLIGHT
};

bool ModelManager_commitActiveModel(
    uint8_t modelIndex,
    ModelConfig &model,
    ActiveModelCommitPolicy policy
);

bool ModelManager_setActiveModelIndex(uint8_t index);

uint8_t ModelManager_getPersistedActiveModelIndex();

bool ModelManager_isActiveModelStorageHealthy();

uint8_t ModelManager_getModelCount();

// Used by backup/restore; UI creation uses appendDefaultModel().
bool ModelManager_saveModelCount(uint8_t count);

// Companion restore helpers.
bool ModelManager_saveImportedModelToStorage(
    uint8_t index,
    const ModelConfig &model
);
bool ModelManager_truncateModelCollection(uint8_t count);

// Appends a default model and returns its one-based index.
bool ModelManager_appendDefaultModel(
    uint8_t &outIndex,
    ModelConfig &outModel
);

// Deletes a model and compacts later slots. The final model cannot be deleted.
bool ModelManager_deleteModel(
    uint8_t index,
    uint8_t &outActiveIndex
);

// Copies a stored model without changing the active slot.
bool ModelManager_copyModel(uint8_t srcIndex, uint8_t dstIndex);

bool ModelManager_resetModel(uint8_t index);

bool ModelManager_renameModel(uint8_t index, const char *newName);

// Returns false and defaults out when no valid record exists.
bool ModelManager_loadTransmitterSettings(TransmitterSettings &out);

bool ModelManager_saveTransmitterSettings(const TransmitterSettings &settings);

// Accent is stored separately from the transmitter settings blob.
UiAccentColor ModelManager_loadUiAccentColor();
bool ModelManager_saveUiAccentColor(UiAccentColor color);

TransmitterSettings ModelManager_createDefaultTransmitterSettings();

RadioControlSettings ModelManager_getRadioControlSettings();
// RAM-only preview for calibration and dead-zone tuning.
bool ModelManager_previewRadioControlSettings(
    const RadioControlSettings &settings
);
bool ModelManager_saveRadioControlSettings(
    const RadioControlSettings &settings
);

// Atomically commits the global input map and active model routing.
bool ModelManager_commitControlConfiguration(
    uint8_t modelIndex,
    const ModelConfig &model,
    const RadioControlSettings &settings
);
void ModelManager_applyRadioControlSettings(ModelConfig &model);

// Recreates model storage with one default model. Core 1 only.
bool ModelManager_factoryReset();

#endif
