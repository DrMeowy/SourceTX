#ifndef MODEL_MANAGER_H
#define MODEL_MANAGER_H

#include <Arduino.h>
#include "Types.h"

// ==========================================================
// MODEL MANAGER
//
// Owns all persistent storage for:
// - up to 10 user-created models (ModelConfig, via ESP32 Preferences/NVS)
// - the active model index
// - global transmitter settings (TransmitterSettings, see Types.h)
//
// Storage format:
// - Each stored blob is wrapped with a magic number, a version
//   byte, and a checksum (see MODEL_MANAGER_STORAGE_VERSION below).
// - If a slot is missing, or fails magic/version/checksum checks,
//   ModelManager transparently falls back to a safe compiled-in
//   default and rewrites that default back to NVS.
// - This means corrupt or first-boot flash can never produce
//   wild channel output: ModelManager_createDefaultModel() is
//   always the fallback.
//
// Threading:
// - All NVS access in this module is expected to happen from
//   core 1 (menu/UI/setup) only. The CRSF task (core 0) never
//   calls into ModelManager or Preferences directly; it only
//   ever reads the currently active model out of SharedState,
//   exactly as before. Nothing in this header changes that.
//
// Compatibility:
// - Every function that existed before Stage 1 keeps the exact
//   same name and signature. Existing callers (MenuManager.cpp,
//   RC_Transmitter.ino) do not need to change for Stage 1.
// ==========================================================

// Persistent records have independent schema versions. A model-layout change
// must not make an unchanged active-index or transmitter-settings record look
// obsolete (and vice versa). Keep the legacy name as a model-schema alias for
// the explicit model migration code in ModelManager.cpp.
#define MODEL_STORAGE_VERSION 14
#define TRANSMITTER_SETTINGS_STORAGE_VERSION 12
#define ACTIVE_INDEX_STORAGE_VERSION 12
#define MODEL_CATALOG_STORAGE_VERSION 1
#define MODEL_MANAGER_STORAGE_VERSION MODEL_STORAGE_VERSION

// ---------------- LIFECYCLE (unchanged signatures) ----------------

void ModelManager_begin();

bool ModelManager_loadModel(uint8_t index);
bool ModelManager_saveActiveModel();

ModelConfig ModelManager_createDefaultModel(uint8_t index);

// ---------------- NEW: EXPLICIT LOAD/SAVE BY SLOT ----------------

// Loads model `index` from NVS into `out`. If the slot is missing
// or corrupt, `out` is filled with the compiled-in default for that
// index and this function returns false (out is still valid either
// way -- check the return value only if you need to distinguish
// "loaded from flash" from "used default").
bool ModelManager_loadModelFromStorage(uint8_t index, ModelConfig &out);

// Loads every model slot using one read-only Preferences session. Missing or
// invalid slots become safe defaults in RAM but are not written merely because
// a menu was opened. Intended for the UI model cache.
void ModelManager_loadAllModels(ModelConfig outModels[MODEL_COUNT_MAX]);

// Saves `model` into NVS slot `index`. Does not change which model
// is active; use ModelManager_setActiveModelIndex for that.
bool ModelManager_saveModelToStorage(uint8_t index, const ModelConfig &model);

// ---------------- NEW: ACTIVE INDEX PERSISTENCE ----------------

// Persists which model index should be auto-loaded on next boot.
bool ModelManager_setActiveModelIndex(uint8_t index);

// Returns the last persisted active index, or 1 if none is stored.
uint8_t ModelManager_getPersistedActiveModelIndex();

// True when the active slot passed its storage envelope/checksum on this boot.
// False means a safe default was recovered and persisted instead.
bool ModelManager_isActiveModelStorageHealthy();

// ---------------- NEW: MODEL MANAGEMENT ----------------

// Returns the number of models currently present in Model Select. Legacy
// installations are migrated once by preserving every materialized slot.
uint8_t ModelManager_getModelCount();

// Persists a validated collection size. Primarily used by backup/restore;
// normal UI creation should use ModelManager_appendDefaultModel().
bool ModelManager_saveModelCount(uint8_t count);

// Creates and persists a new default model at the end of the collection.
// Returns its one-based index and complete configuration on success.
bool ModelManager_appendDefaultModel(
    uint8_t &outIndex,
    ModelConfig &outModel
);

// Removes a model and compacts all later models so displayed numbering remains
// contiguous. The final model cannot be deleted. `outActiveIndex` reports the
// corrected persisted active model after compaction.
bool ModelManager_deleteModel(
    uint8_t index,
    uint8_t &outActiveIndex
);

// Copies the complete stored model at `srcIndex` into `dstIndex`, including
// name, description, image, routing, and all tuning. Does not change active.
bool ModelManager_copyModel(uint8_t srcIndex, uint8_t dstIndex);

// Resets the stored model at `index` back to its compiled-in
// default (ModelManager_createDefaultModel) and saves it to NVS.
bool ModelManager_resetModel(uint8_t index);

// Renames the stored model at `index`. `newName` is copied safely
// (truncated to fit ModelConfig::name) and the change is persisted.
bool ModelManager_renameModel(uint8_t index, const char *newName);

// ---------------- NEW: GLOBAL TRANSMITTER SETTINGS ----------------

// Loads global transmitter settings from NVS into `out`. Returns
// false (with `out` filled from compiled-in defaults) if nothing
// valid was stored yet.
bool ModelManager_loadTransmitterSettings(TransmitterSettings &out);

// Persists global transmitter settings to NVS.
bool ModelManager_saveTransmitterSettings(const TransmitterSettings &settings);

// Accent is stored as an independent preference so adding color choices does
// not invalidate model or transmitter-setting blobs from earlier firmware.
UiAccentColor ModelManager_loadUiAccentColor();
bool ModelManager_saveUiAccentColor(UiAccentColor color);

TransmitterSettings ModelManager_createDefaultTransmitterSettings();

// ---------------- GLOBAL PHYSICAL CONTROL PROFILE ----------------

RadioControlSettings ModelManager_getRadioControlSettings();
bool ModelManager_saveRadioControlSettings(
    const RadioControlSettings &settings
);
void ModelManager_applyRadioControlSettings(ModelConfig &model);

// ---------------- NEW: FACTORY RESET ----------------

// Erases the entire ModelManager NVS namespace and creates one default model,
// the active index, and default transmitter settings. Safe to call on core 1.
// Does not touch SystemMode; caller is responsible for making sure
// this only runs in SYSTEM_MODE_TX (the settings UI enforces this).
bool ModelManager_factoryReset();

#endif
