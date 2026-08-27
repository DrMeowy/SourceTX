#include "SourceTxStorage.h"

#include <esp_partition.h>
#include <nvs_flash.h>

#include "Debug.h"
#include "StorageHealth.h"

namespace {

constexpr char MODEL_PARTITION[] = "modelnvs";

bool initialized = false;
const char *activeModelPartition = nullptr;
bool recoveryRequired = false;

}  // namespace

void SourceTxStorage_begin() {
    if (initialized) return;
    initialized = true;

    const esp_partition_t *partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA,
        ESP_PARTITION_SUBTYPE_DATA_NVS,
        MODEL_PARTITION
    );
    if (partition == nullptr) {
        DEBUG_PRINTLN(
            "[STORAGE] Dedicated model NVS absent; default NVS active"
        );
        return;
    }

    esp_err_t result = nvs_flash_init_partition(MODEL_PARTITION);
    if (result != ESP_OK) {
        recoveryRequired = true;
        StorageHealth_noteValidationFailure();
        DEBUG_PRINTF(
            "[STORAGE] Dedicated model NVS requires recovery: %d; data preserved\n",
            (int)result
        );
        return;
    }

    activeModelPartition = MODEL_PARTITION;
    DEBUG_PRINTLN("[STORAGE] Dedicated model NVS active: 128K");
}

bool SourceTxStorage_recoveryRequired() {
    return recoveryRequired;
}

bool SourceTxStorage_openModelPreferences(
    Preferences &preferences,
    const char *nameSpace,
    bool readOnly
) {
    if (!initialized) SourceTxStorage_begin();
    if (recoveryRequired) return false;
    return preferences.begin(nameSpace, readOnly, activeModelPartition);
}
