#include "FirmwareUpdateManager.h"

#include "Config.h"

#if SOURCETX_WIFI_UPDATE

#include <esp_ota_ops.h>
#include <sdkconfig.h>

#include "Debug.h"
#include "SharedState.h"
#include "RuntimeSupervisor.h"
#include "SecureUpdatePortal.h"

namespace {

FirmwareUpdateCapabilities capabilities;
const esp_partition_t *runningPartition = nullptr;
uint32_t validationStartedMs = 0;

}  // namespace

void FirmwareUpdateManager_begin() {
    capabilities.usbPlatformIo = true;
    capabilities.wifiUpdateCompiled = true;
    capabilities.signingKeyProvisioned = SecureUpdatePortal_keyProvisioned();
    runningPartition = esp_ota_get_running_partition();
    const esp_partition_t *next = esp_ota_get_next_update_partition(nullptr);
    capabilities.dualSlotLayout = runningPartition != nullptr && next != nullptr &&
        runningPartition->address != next->address;
    capabilities.wireless = capabilities.dualSlotLayout &&
        capabilities.signingKeyProvisioned;
#if CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
    capabilities.rollback = capabilities.dualSlotLayout;
#else
    capabilities.rollback = false;
#endif
    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
    capabilities.pendingBootValidation =
        runningPartition != nullptr &&
        esp_ota_get_state_partition(runningPartition, &state) == ESP_OK &&
        state == ESP_OTA_IMG_PENDING_VERIFY;
    capabilities.bootValidated = !capabilities.pendingBootValidation;
    validationStartedMs = millis();
    DEBUG_PRINTF(
        "[SYSTEM] Firmware updater: USB, %s slots, rollback %s, boot %s\n",
        capabilities.dualSlotLayout ? "dual" : "single",
        capabilities.rollback ? "ready" : "off",
        capabilities.pendingBootValidation ? "pending" : "valid"
    );
}

void FirmwareUpdateManager_update() {
    if (!capabilities.pendingBootValidation) return;
    if (millis() - validationStartedMs < 12000U) return;
    const RuntimeSupervisorSnapshot supervisor = RuntimeSupervisor_snapshot();
    if (
        SharedState_getSystemMode() != SYSTEM_MODE_TX ||
        supervisor.channelPipelineFault ||
        supervisor.lowMemoryWarning
    ) {
        return;
    }
    const esp_err_t result = esp_ota_mark_app_valid_cancel_rollback();
    if (result == ESP_OK) {
        capabilities.pendingBootValidation = false;
        capabilities.bootValidated = true;
        DEBUG_PRINTLN("[UPDATE] New application marked valid after health window");
    } else {
        DEBUG_PRINTF("[UPDATE] Boot validation failed: %d\n", (int)result);
    }
}

FirmwareUpdateCapabilities FirmwareUpdateManager_capabilities() {
    return capabilities;
}

#else

#include "Debug.h"

namespace {

FirmwareUpdateCapabilities capabilities;

}  // namespace

void FirmwareUpdateManager_begin() {
    capabilities = FirmwareUpdateCapabilities();
    capabilities.usbPlatformIo = true;
    capabilities.wifiUpdateCompiled = false;
    capabilities.wireless = false;
    capabilities.dualSlotLayout = false;
    capabilities.rollback = false;
    capabilities.pendingBootValidation = false;
    capabilities.bootValidated = true;
    capabilities.signingKeyProvisioned = false;
    DEBUG_PRINTLN("[SYSTEM] Firmware updater: USB-only lean build");
}

void FirmwareUpdateManager_update() {
}

FirmwareUpdateCapabilities FirmwareUpdateManager_capabilities() {
    return capabilities;
}

#endif
