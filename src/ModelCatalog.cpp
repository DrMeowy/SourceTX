#include "ModelCatalog.h"

#include <string.h>

namespace {

void copyText(char *destination, size_t capacity, const char *source) {
    if (destination == nullptr || capacity == 0) return;
    const char *safeSource = source == nullptr ? "" : source;
    strncpy(destination, safeSource, capacity - 1);
    destination[capacity - 1] = '\0';
}

}  // namespace

void ModelCatalog_clear(ModelCatalog &catalog) {
    catalog = ModelCatalog();
}

bool ModelCatalog_setIdentity(
    ModelCatalog &catalog,
    uint8_t oneBasedIndex,
    const char *name,
    const char *vehicleDescription,
    ModelImageId imageId
) {
    if (oneBasedIndex < 1 || oneBasedIndex > MODEL_COUNT_MAX) return false;

    ModelCatalogEntry &entry = catalog.entries[oneBasedIndex - 1];
    copyText(entry.name, sizeof(entry.name), name);
    copyText(
        entry.vehicleDescription,
        sizeof(entry.vehicleDescription),
        vehicleDescription
    );
    entry.imageId = imageId < MODEL_IMAGE_COUNT
        ? imageId
        : MODEL_IMAGE_BUGGY;
    entry.enabled = true;
    if (catalog.count < oneBasedIndex) catalog.count = oneBasedIndex;
    return true;
}

bool ModelCatalog_setModel(
    ModelCatalog &catalog,
    uint8_t oneBasedIndex,
    const ModelConfig &model
) {
    return ModelCatalog_setIdentity(
        catalog,
        oneBasedIndex,
        model.name,
        model.vehicleDescription,
        model.imageId
    );
}

bool ModelCatalog_remove(ModelCatalog &catalog, uint8_t oneBasedIndex) {
    if (oneBasedIndex < 1 || oneBasedIndex > catalog.count) return false;
    for (uint8_t destination = oneBasedIndex;
         destination < catalog.count;
         destination++) {
        catalog.entries[destination - 1] = catalog.entries[destination];
    }
    catalog.entries[catalog.count - 1] = ModelCatalogEntry();
    catalog.count--;
    return true;
}
