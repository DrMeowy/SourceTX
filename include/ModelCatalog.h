#ifndef MODEL_CATALOG_H
#define MODEL_CATALOG_H

#include "Config.h"
#include "Types.h"

// Compact, menu-facing identity for one model. Full ModelConfig payloads stay in NVS until a model is
// activated or edited.
struct ModelCatalogEntry {
    char name[sizeof(ModelConfig::name)] = {0};
    char vehicleDescription[sizeof(ModelConfig::vehicleDescription)] = {0};
    ModelImageId imageId = MODEL_IMAGE_BUGGY;
    uint32_t receiverSerial = 0;
    uint32_t receiverHardwareId = 0;
    // Used when bindingEnabled is true.
    uint8_t modelMatchId = 0;
    uint8_t bindingIdentityType = 0;
    bool enabled = false;
    bool bindingEnabled = false;
};

struct ModelCatalog {
    uint8_t count = 0;
    ModelCatalogEntry entries[MODEL_COUNT_MAX];
};

// These helpers are storage-independent so catalog behavior remains easy to
// regression-test when MODEL_COUNT_MAX is raised in the future.
void ModelCatalog_clear(ModelCatalog &catalog);
bool ModelCatalog_setIdentity(
    ModelCatalog &catalog,
    uint8_t oneBasedIndex,
    const char *name,
    const char *vehicleDescription,
    ModelImageId imageId
);
bool ModelCatalog_setModel(
    ModelCatalog &catalog,
    uint8_t oneBasedIndex,
    const ModelConfig &model
);
bool ModelCatalog_remove(ModelCatalog &catalog, uint8_t oneBasedIndex);

static_assert(
    sizeof(ModelCatalogEntry) <= 64,
    "Model catalog entry must remain compact"
);
static_assert(
    MODEL_COUNT_MAX <= 255,
    "Model catalog indices require an 8-bit slot count"
);

#endif
