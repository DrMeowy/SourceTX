#include "FirmwareUpdateManager.h"

#include "Config.h"

#if SOURCETX_WIFI_UPDATE || SOURCETX_RECOVERY_LAUNCHER

#include <esp_ota_ops.h>
#include <sdkconfig.h>
#include <stdio.h>
#include <string.h>

#include "Debug.h"
#include "CrsfTransportHealth.h"
#include "FirmwareInfo.h"
#include "FirmwareUpdateJournal.h"
#include "SharedState.h"
#include "RuntimeSupervisor.h"
#include "SourceTxUpdater.h"

namespace {

FirmwareUpdateCapabilities capabilities;
const esp_partition_t *runningPartition = nullptr;
uint32_t validationStartedMs = 0;
uint32_t validationHealthySinceMs = 0;
uint32_t validationBaselineTxFrames = 0;
uint32_t validationBaselineTxErrors = 0;
bool validationBaselineCaptured = false;
FirmwareUpdateNotice notice;

FirmwareUpdateJournalRecord pendingRecord;
bool pendingRecordValid = false;

bool clearRecord() {
    const bool cleared = FirmwareUpdateJournal_clear();
    if (cleared) {
        pendingRecord = FirmwareUpdateJournalRecord();
        pendingRecordValid = false;
    }
    return cleared;
}

void publishResult(
    FirmwareUpdateResult result,
    const FirmwareUpdateJournalRecord &record
) {
    notice = FirmwareUpdateNotice();
    notice.result = result;
    snprintf(
        notice.previousVersion,
        sizeof(notice.previousVersion),
        "%s",
        record.fromVersion
    );
    snprintf(
        notice.currentVersion,
        sizeof(notice.currentVersion),
        "%s",
        SOURCETX_FIRMWARE_VERSION
    );
}

}  // namespace

void FirmwareUpdateManager_begin() {
    notice = FirmwareUpdateNotice();
    capabilities.usbPlatformIo = true;
    capabilities.wifiUpdateCompiled = true;
    capabilities.signingKeyProvisioned = SourceTxUpdater_keyProvisioned();
    runningPartition = esp_ota_get_running_partition();
    const esp_partition_t *next = esp_ota_get_next_update_partition(nullptr);
    capabilities.dualSlotLayout = runningPartition != nullptr && next != nullptr &&
        runningPartition->address != next->address;
    capabilities.wireless =
        (capabilities.dualSlotLayout || SOURCETX_RECOVERY_LAUNCHER) &&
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
    validationHealthySinceMs = 0;
    validationBaselineTxFrames = 0;
    validationBaselineTxErrors = 0;
    validationBaselineCaptured = false;
    pendingRecordValid = FirmwareUpdateJournal_load(pendingRecord);
    if (pendingRecordValid) {
        if (strcmp(SOURCETX_FIRMWARE_VERSION, pendingRecord.targetVersion) == 0) {
            if (!capabilities.pendingBootValidation) {
                publishResult(FIRMWARE_UPDATE_RESULT_INSTALLED, pendingRecord);
                clearRecord();
            }
        } else if (
            strcmp(SOURCETX_FIRMWARE_VERSION, pendingRecord.fromVersion) == 0
        ) {
            publishResult(FIRMWARE_UPDATE_RESULT_ROLLED_BACK, pendingRecord);
            clearRecord();
        } else {
            clearRecord();
        }
    } else if (capabilities.pendingBootValidation) {
        // Missing journals are valid for updates installed by older firmware.
        pendingRecord = FirmwareUpdateJournalRecord();
        snprintf(
            pendingRecord.fromVersion,
            sizeof(pendingRecord.fromVersion),
            "%s",
            "UNKNOWN"
        );
        snprintf(
            pendingRecord.targetVersion,
            sizeof(pendingRecord.targetVersion),
            "%s",
            SOURCETX_FIRMWARE_VERSION
        );
        pendingRecordValid = true;
    }
    DEBUG_PRINTF(
        "[SYSTEM] Firmware updater: USB, %s slots, rollback %s, boot %s\n",
        capabilities.dualSlotLayout ? "dual" : "single",
        capabilities.rollback ? "ready" : "off",
        capabilities.pendingBootValidation ? "pending" : "valid"
    );
}

void FirmwareUpdateManager_update() {
    if (!capabilities.pendingBootValidation) return;
    const uint32_t now = millis();
    const CrsfTransportHealthSnapshot transport =
        CrsfTransportHealth_snapshot();
    if (!validationBaselineCaptured) {
        validationBaselineCaptured = true;
        validationBaselineTxFrames = transport.txFrames;
        validationBaselineTxErrors = transport.txErrors;
        return;
    }
    if (transport.txErrors != validationBaselineTxErrors) {
        // A recovered transient starts a fresh healthy transport window.
        validationBaselineTxErrors = transport.txErrors;
        validationBaselineTxFrames = transport.txFrames;
        validationHealthySinceMs = 0;
        return;
    }
    const RuntimeSupervisorSnapshot supervisor = RuntimeSupervisor_snapshot();
    RcChannelState channels;
    const bool channelPathHealthy =
        SharedState_getRcSnapshot(channels, 0) &&
        channels.lastUpdateMs != 0 &&
        SharedState_rcSnapshotAgeMs(channels) <= SAFETY_CHANNEL_STALE_MS;
    if (
        SharedState_getSystemMode() != SYSTEM_MODE_TX ||
        supervisor.channelPipelineFault ||
        supervisor.lowMemoryWarning ||
        !channelPathHealthy ||
        !pendingRecordValid ||
        transport.txFrames <= validationBaselineTxFrames
    ) {
        validationHealthySinceMs = 0;
        return;
    }
    if (validationHealthySinceMs == 0) validationHealthySinceMs = now;
    if (now - validationStartedMs < 12000U ||
        now - validationHealthySinceMs < 3000U ||
        transport.txFrames - validationBaselineTxFrames < 100U) return;
    const esp_err_t result = esp_ota_mark_app_valid_cancel_rollback();
    if (result == ESP_OK) {
        capabilities.pendingBootValidation = false;
        capabilities.bootValidated = true;
        if (pendingRecordValid) {
            publishResult(FIRMWARE_UPDATE_RESULT_INSTALLED, pendingRecord);
            clearRecord();
        }
        DEBUG_PRINTLN("[UPDATE] New application marked valid after health window");
    } else {
        DEBUG_PRINTF("[UPDATE] Boot validation failed: %d\n", (int)result);
    }
}

bool FirmwareUpdateManager_recordPending(const char *targetVersion) {
    if (targetVersion == nullptr || targetVersion[0] == '\0') return false;
    const bool saved = FirmwareUpdateJournal_record(
        SOURCETX_FIRMWARE_VERSION,
        targetVersion
    );
    if (saved) {
        snprintf(pendingRecord.fromVersion, sizeof(pendingRecord.fromVersion),
            "%s", SOURCETX_FIRMWARE_VERSION);
        snprintf(pendingRecord.targetVersion, sizeof(pendingRecord.targetVersion),
            "%s", targetVersion);
        pendingRecordValid = true;
    }
    return saved;
}

bool FirmwareUpdateManager_cancelPending() {
    return clearRecord();
}

FirmwareUpdateCapabilities FirmwareUpdateManager_capabilities() {
    return capabilities;
}

FirmwareUpdateNotice FirmwareUpdateManager_notice() {
    return notice;
}

#else

#include "Debug.h"
#include "SourceTxUpdater.h"

namespace {

FirmwareUpdateCapabilities capabilities;

}  // namespace

void FirmwareUpdateManager_begin() {
    capabilities = FirmwareUpdateCapabilities();
    capabilities.usbPlatformIo = true;
    capabilities.wifiUpdateCompiled = SOURCETX_RECOVERY_LAUNCHER != 0;
    capabilities.wireless = SOURCETX_RECOVERY_LAUNCHER != 0 &&
        SourceTxUpdater_keyProvisioned();
    capabilities.dualSlotLayout = false;
    capabilities.rollback = false;
    capabilities.pendingBootValidation = false;
    capabilities.bootValidated = true;
    capabilities.signingKeyProvisioned = SourceTxUpdater_keyProvisioned();
    DEBUG_PRINTLN(SOURCETX_RECOVERY_LAUNCHER
        ? "[SYSTEM] Firmware updater: standalone recovery mode"
        : "[SYSTEM] Firmware updater: USB-only lean build");
}

void FirmwareUpdateManager_update() {
}

bool FirmwareUpdateManager_recordPending(const char *) { return false; }
bool FirmwareUpdateManager_cancelPending() { return false; }

FirmwareUpdateCapabilities FirmwareUpdateManager_capabilities() {
    return capabilities;
}

FirmwareUpdateNotice FirmwareUpdateManager_notice() {
    return FirmwareUpdateNotice();
}

#endif
