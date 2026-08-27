#include "ModelTransferManager.h"

#include <Preferences.h>
#include <esp_heap_caps.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "ModelManager.h"
#include "DashboardLayoutStore.h"
#include "DashboardLayoutValidation.h"
#include "GpsLapTimer.h"
#include "HardwareProvisioningManager.h"
#include "ModelSignalProcessor.h"
#include "ModelTimer.h"
#include "ReceiverFailsafeVerificationStore.h"
#include "ReceiverMatchController.h"
#include "ReceiverProfileBindingStore.h"
#include "RuntimeControlManager.h"
#include "RuntimeSafety.h"
#include "SharedState.h"
#include "TouchControlManager.h"
#include "TransmitterMenuIds.h"
#include "UiManager.h"

namespace {

constexpr uint32_t TRANSFER_MAGIC = 0x5354584DU;  // STXM
constexpr uint32_t DASHBOARD_TRANSFER_MAGIC = 0x53545844U;  // STXD
// Stable prefix followed by a versioned, checksummed model envelope.
constexpr uint16_t TRANSFER_VERSION = MODEL_STORAGE_VERSION;
constexpr const char *PREFIX = "SOURCETX_MODEL:";
constexpr const char *COMMAND_PREFIX = "SOURCETX_XFER:";
constexpr uint8_t USB_PROTOCOL_VERSION = 2;
constexpr const char *TRANSFER_NAMESPACE = "model_xfer";
constexpr int ITEM_COUNT = 4;

struct TransferEnvelope {
    uint32_t magic = TRANSFER_MAGIC;
    uint16_t version = TRANSFER_VERSION;
    uint16_t payloadSize = sizeof(ModelConfig);
    ModelConfig model;
    uint32_t checksum = 0;
};

struct DashboardTransferEnvelope {
    uint32_t magic = DASHBOARD_TRANSFER_MAGIC;
    uint16_t version = DASHBOARD_SCHEMA_VERSION;
    uint16_t payloadSize = sizeof(DashboardLayoutSchema1);
    DashboardLayoutSchema1 layout;
    uint32_t checksum = 0;
};

static_assert(sizeof(DashboardTransferEnvelope) == 832,
    "Dashboard transfer envelope changed");

ModelTransferManager_NavigateFn navigateFn = nullptr;
ModelTransferManager_RedrawFn redrawFn = nullptr;
int selected = 0;
bool restoreConfirm = false;
bool importing = false;
bool stateCleanupFailed = false;
char statusText[80] = "READY";
char *importText = nullptr;
size_t importLength = 0;
uint8_t exportNextSlot = 0;
uint8_t exportLastSlot = 0;
constexpr size_t MODEL_IMPORT_CAPACITY =
    sizeof(TransferEnvelope) * 2 + 64;
constexpr size_t DASHBOARD_IMPORT_CAPACITY =
    sizeof(DashboardTransferEnvelope) * 2 + 64;
constexpr size_t IMPORT_CAPACITY =
    MODEL_IMPORT_CAPACITY > DASHBOARD_IMPORT_CAPACITY
        ? MODEL_IMPORT_CAPACITY : DASHBOARD_IMPORT_CAPACITY;
TransferEnvelope envelopeScratch;
DashboardTransferEnvelope dashboardEnvelopeScratch;
ModelConfig normalizedScratch;
ModelConfig activeScratch;

void navigate(UiScreen screen) { if (navigateFn != nullptr) navigateFn(screen); }
void redraw() { if (redrawFn != nullptr) redrawFn(); }

uint32_t checksum(const TransferEnvelope &envelope) {
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&envelope.model);
    uint32_t hash = 2166136261UL;
    for (size_t i = 0; i < sizeof(envelope.model); i++) {
        hash ^= bytes[i];
        hash *= 16777619UL;
    }
    hash ^= envelope.magic;
    hash *= 16777619UL;
    hash ^= ((uint32_t)envelope.version << 16) | envelope.payloadSize;
    return hash;
}

uint32_t checksum(const DashboardTransferEnvelope &envelope) {
    const uint8_t *bytes =
        reinterpret_cast<const uint8_t *>(&envelope.layout);
    uint32_t hash = 2166136261UL;
    for (size_t i = 0; i < sizeof(envelope.layout); i++) {
        hash ^= bytes[i];
        hash *= 16777619UL;
    }
    hash ^= envelope.magic;
    hash *= 16777619UL;
    hash ^= ((uint32_t)envelope.version << 16) | envelope.payloadSize;
    return hash;
}

bool valid(const TransferEnvelope &envelope) {
    return envelope.magic == TRANSFER_MAGIC &&
        envelope.version == TRANSFER_VERSION &&
        envelope.payloadSize == sizeof(ModelConfig) &&
        envelope.checksum == checksum(envelope);
}

bool valid(const DashboardTransferEnvelope &envelope) {
    if (envelope.magic != DASHBOARD_TRANSFER_MAGIC ||
        envelope.version != DASHBOARD_SCHEMA_VERSION ||
        envelope.payloadSize != sizeof(DashboardLayoutSchema1) ||
        envelope.checksum != checksum(envelope)) return false;
    DashboardLayoutSchema1 candidate = envelope.layout;
    return DashboardLayout_validateAndRepair(candidate) !=
        DASHBOARD_LAYOUT_UNSUPPORTED_SCHEMA;
}

bool currentEnvelope(TransferEnvelope &envelope, uint8_t &modelIndex) {
    envelope = TransferEnvelope();
    modelIndex = 1;
    if (!SharedState_getActiveModel(envelope.model, modelIndex)) return false;
    envelope.checksum = checksum(envelope);
    return true;
}

bool storedEnvelope(uint8_t modelIndex, TransferEnvelope &envelope) {
    envelope = TransferEnvelope();
    bool fallbackPersisted = false;
    const bool loaded = ModelManager_loadModelFromStorage(
        modelIndex, envelope.model, &fallbackPersisted);
    if (!loaded && !fallbackPersisted) return false;
    envelope.checksum = checksum(envelope);
    return true;
}

bool applyTransferredModel(uint8_t modelIndex, const ModelConfig &model) {
    ModelConfig &normalized = normalizedScratch;
    normalized = model;
    const bool inheritedConfigurationInhibit =
        RuntimeSafety_snapshot().configurationInhibit;
    RuntimeSafety_setConfigurationInhibit(true);
    if (!ModelManager_commitActiveModel(
            modelIndex,
            normalized,
            ACTIVE_MODEL_COMMIT_REQUIRE_PREFLIGHT
        )) {
        if (!inheritedConfigurationInhibit &&
            !RuntimeSafety_snapshot().faultInhibit) {
            RuntimeSafety_setConfigurationInhibit(false);
        }
        return false;
    }

    // Reconfigure every live consumer while the short transaction gate is
    // still held. Fresh preflight takes over before that gate is released.
    RuntimeControlManager_resetForModel();
    ModelSignalProcessor_requestDynamicReset();
    ModelTimer_configure(
        normalized.timer,
        normalized.timer2,
        normalized.timerButtonStartChannel[0],
        normalized.timerButtonStartChannel[1],
        true);
    UiManager_setModelLabel(
        modelIndex,
        normalized.name,
        normalized.vehicleDescription,
        normalized.imageId);
    UiManager_setDashboardConfiguration(normalized.dashboard);
    if (!inheritedConfigurationInhibit) {
        RuntimeSafety_setConfigurationInhibit(false);
    }
    return true;
}

bool clearReplacedModelState(uint8_t modelIndex) {
    const bool bindingsCleared =
        ReceiverProfileBindingStore_onModelReplaced(modelIndex);
    const bool receiptCleared =
        ReceiverFailsafeVerificationStore_invalidate(modelIndex);
    const bool touchCleared =
        TouchControlManager_onModelReplaced(modelIndex);
    const bool gpsCleared = GpsLapTimer_onModelReset(modelIndex);
    ReceiverMatchController_modelCatalogChanged();
    return bindingsCleared && receiptCleared && touchCleared && gpsCleared;
}

bool finishTransferredModelState(uint8_t modelIndex) {
    stateCleanupFailed = !clearReplacedModelState(modelIndex);
    if (!stateCleanupFailed) return true;
    RuntimeSafety_setFaultInhibit(true);
    return false;
}

bool backupAvailable() {
    Preferences preferences;
    if (!preferences.begin(TRANSFER_NAMESPACE, true)) return false;
    TransferEnvelope &envelope = envelopeScratch;
    const size_t read = preferences.getBytes(
        "backup", &envelope, sizeof(envelope));
    preferences.end();
    return read == sizeof(envelope) && valid(envelope);
}

void backupCurrent() {
    TransferEnvelope &envelope = envelopeScratch;
    uint8_t modelIndex = 1;
    if (!currentEnvelope(envelope, modelIndex)) {
        snprintf(statusText, sizeof(statusText), "ACTIVE MODEL UNAVAILABLE");
        redraw();
        return;
    }
    Preferences preferences;
    const bool opened = preferences.begin(TRANSFER_NAMESPACE, false);
    const bool saved = opened && preferences.putBytes(
        "backup", &envelope, sizeof(envelope)) == sizeof(envelope);
    if (opened) preferences.end();
    snprintf(statusText, sizeof(statusText), "%s",
        saved ? "MODEL BACKUP SAVED" : "BACKUP FAILED");
    restoreConfirm = false;
    redraw();
}

void restoreBackup() {
    if (!restoreConfirm) {
        restoreConfirm = true;
        snprintf(statusText, sizeof(statusText),
            "TAP RESTORE AGAIN TO REPLACE ACTIVE MODEL");
        redraw();
        return;
    }
    Preferences preferences;
    TransferEnvelope &envelope = envelopeScratch;
    const bool opened = preferences.begin(TRANSFER_NAMESPACE, true);
    bool okay = opened && preferences.getBytes(
        "backup", &envelope, sizeof(envelope)) == sizeof(envelope);
    if (opened) preferences.end();
    uint8_t modelIndex = 1;
    ModelConfig &ignored = activeScratch;
    stateCleanupFailed = false;
    okay = okay && valid(envelope) &&
        SharedState_getActiveModel(ignored, modelIndex) &&
        applyTransferredModel(modelIndex, envelope.model);
    if (okay) okay = finishTransferredModelState(modelIndex);
    snprintf(statusText, sizeof(statusText), "%s",
        stateCleanupFailed ? "RESTORED; MODEL STATE RESET FAILED" :
        okay ? "BACKUP RESTORED" : "NO VALID BACKUP");
    restoreConfirm = false;
    redraw();
}

char hexDigit(uint8_t value) {
    return value < 10 ? (char)('0' + value) : (char)('A' + value - 10);
}

void writeHexBytes(const void *value, size_t length) {
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(value);
    char pair[3] = {0};
    for (size_t i = 0; i < length; i++) {
        pair[0] = hexDigit(bytes[i] >> 4);
        pair[1] = hexDigit(bytes[i] & 0x0F);
        Serial.print(pair);
    }
}

void writeEnvelopeHex(const TransferEnvelope &envelope) {
    writeHexBytes(&envelope, sizeof(envelope));
}

int hexValue(char value) {
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    return -1;
}

void exportCurrent() {
    TransferEnvelope &envelope = envelopeScratch;
    uint8_t modelIndex = 1;
    if (!currentEnvelope(envelope, modelIndex)) return;
    Serial.print(PREFIX);
    writeEnvelopeHex(envelope);
    Serial.println();
    snprintf(statusText, sizeof(statusText),
        "MODEL EXPORTED TO USB SERIAL");
    restoreConfirm = false;
    redraw();
}

bool writeSlotEnvelope(uint8_t modelIndex) {
    TransferEnvelope &envelope = envelopeScratch;
    if (!storedEnvelope(modelIndex, envelope)) {
        Serial.printf("%sERR:EXPORT:%u\n", COMMAND_PREFIX, modelIndex);
        exportNextSlot = 0;
        exportLastSlot = 0;
        return false;
    }
    Serial.printf("%sMODEL:%u:", COMMAND_PREFIX, modelIndex);
    writeEnvelopeHex(envelope);
    Serial.println();
    return true;
}

void stopImport(const char *message) {
    importing = false;
    importLength = 0;
    snprintf(statusText, sizeof(statusText), "%s", message);
    redraw();
}

bool ensureImportBuffer() {
    if (importText != nullptr) return true;
    importText = static_cast<char *>(heap_caps_malloc(
        IMPORT_CAPACITY, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (importText == nullptr) {
        importText = static_cast<char *>(malloc(IMPORT_CAPACITY));
    }
    return importText != nullptr;
}

void releaseImportBuffer() {
    if (importText != nullptr) heap_caps_free(importText);
    importText = nullptr;
    importLength = 0;
}

void startImport() {
    restoreConfirm = false;
    if (!ensureImportBuffer()) {
        snprintf(statusText, sizeof(statusText), "IMPORT BUFFER UNAVAILABLE");
        redraw();
        return;
    }
    importLength = 0;
    importing = true;
    snprintf(statusText, sizeof(statusText),
        "PASTE SOURCETX MODEL LINE INTO USB SERIAL");
    redraw();
}

bool decodeEnvelopeHex(
    const char *hex, size_t hexLength, TransferEnvelope &envelope
) {
    if (hexLength != sizeof(envelope) * 2) return false;
    uint8_t *bytes = reinterpret_cast<uint8_t *>(&envelope);
    for (size_t i = 0; i < sizeof(envelope); i++) {
        const int high = hexValue(hex[i * 2]);
        const int low = hexValue(hex[i * 2 + 1]);
        if (high < 0 || low < 0) return false;
        bytes[i] = (uint8_t)((high << 4) | low);
    }
    return valid(envelope);
}

bool decodeDashboardEnvelopeHex(
    const char *hex,
    size_t hexLength,
    DashboardTransferEnvelope &envelope
) {
    if (hexLength != sizeof(envelope) * 2) return false;
    uint8_t *bytes = reinterpret_cast<uint8_t *>(&envelope);
    for (size_t i = 0; i < sizeof(envelope); i++) {
        const int high = hexValue(hex[i * 2]);
        const int low = hexValue(hex[i * 2 + 1]);
        if (high < 0 || low < 0) return false;
        bytes[i] = (uint8_t)((high << 4) | low);
    }
    return valid(envelope);
}

void decodeImport() {
    importText[importLength] = '\0';
    const size_t prefixLength = strlen(PREFIX);
    if (strncmp(importText, PREFIX, prefixLength) != 0) {
        stopImport("INVALID MODEL EXPORT LINE");
        return;
    }
    TransferEnvelope &envelope = envelopeScratch;
    if (!decodeEnvelopeHex(
            importText + prefixLength,
            importLength - prefixLength,
            envelope)) {
        stopImport("MODEL DATA INVALID OR INCOMPATIBLE");
        return;
    }
    uint8_t modelIndex = 1;
    ModelConfig &oldModel = activeScratch;
    stateCleanupFailed = false;
    bool okay = valid(envelope) &&
        SharedState_getActiveModel(oldModel, modelIndex) &&
        applyTransferredModel(modelIndex, envelope.model);
    if (okay) okay = finishTransferredModelState(modelIndex);
    stopImport(stateCleanupFailed ? "IMPORTED; MODEL STATE RESET FAILED" :
        okay ? "MODEL IMPORTED" : "MODEL IMPORT REJECTED");
}

void sendReady() {
    const uint8_t activeIndex =
        ModelManager_getPersistedActiveModelIndex();
    Serial.printf(
        "%sREADY:%u:%u:%u:%u:%u\n",
        COMMAND_PREFIX,
        USB_PROTOCOL_VERSION,
        TRANSFER_VERSION,
        (unsigned)sizeof(ModelConfig),
        ModelManager_getModelCount(),
        activeIndex
    );
}

bool importSlot(
    uint8_t modelIndex,
    const TransferEnvelope &envelope
) {
    const uint8_t modelCount = ModelManager_getModelCount();
    if (modelIndex < 1 || modelIndex > modelCount + 1 || !valid(envelope)) {
        return false;
    }
    ModelConfig &activeModel = activeScratch;
    uint8_t activeIndex = 1;
    if (!SharedState_getActiveModel(activeModel, activeIndex, 0)) return false;
    stateCleanupFailed = false;
    const bool saved = modelIndex == activeIndex
        ? applyTransferredModel(modelIndex, envelope.model)
        : ModelManager_saveImportedModelToStorage(
            modelIndex,
            envelope.model
        );
    if (!saved) return false;
    return finishTransferredModelState(modelIndex);
}

bool parseIndex(const char *text, int minimum, int maximum, int &result) {
    if (text == nullptr || *text == '\0') return false;
    char *end = nullptr;
    const long parsed = strtol(text, &end, 10);
    if (end == text || *end != '\0' || parsed < minimum || parsed > maximum) {
        return false;
    }
    result = (int)parsed;
    return true;
}

void sendDashboardLayout() {
    DashboardTransferEnvelope &envelope = dashboardEnvelopeScratch;
    envelope = DashboardTransferEnvelope();
    if (!DashboardLayoutStore_load(envelope.layout)) {
        DashboardLayout_makeClassic(envelope.layout);
    }
    envelope.checksum = checksum(envelope);
    ModelConfig model;
    uint8_t modelIndex = 1;
    const uint8_t activeDashboard =
        SharedState_getActiveModel(model, modelIndex, 0) &&
        DashboardLayout_isPageEnabled(
            envelope.layout, model.dashboard.activeDashboard)
        ? model.dashboard.activeDashboard
        : DASHBOARD_CLASSIC_PAGE_INDEX;
    Serial.printf("%sDASHBOARD:%u:", COMMAND_PREFIX, activeDashboard);
    writeHexBytes(&envelope, sizeof(envelope));
    Serial.println();
}

bool saveDashboardLayout(const DashboardTransferEnvelope &envelope) {
    DashboardLayoutSchema1 candidate = envelope.layout;
    if (DashboardLayout_validateAndRepair(candidate) ==
        DASHBOARD_LAYOUT_UNSUPPORTED_SCHEMA) return false;
    DashboardLayoutSchema1 previous;
    if (!DashboardLayoutStore_load(previous)) {
        DashboardLayout_makeClassic(previous);
    }
    if (!DashboardLayoutStore_save(candidate)) return false;

    ModelConfig model;
    uint8_t modelIndex = 1;
    if (!SharedState_getActiveModel(model, modelIndex, 0)) return true;
    if (DashboardLayout_isPageEnabled(
            candidate, model.dashboard.activeDashboard)) return true;

    model.dashboard.activeDashboard = DASHBOARD_CLASSIC_PAGE_INDEX;
    if (!ModelManager_commitActiveModel(
            modelIndex, model, ACTIVE_MODEL_COMMIT_LIVE_TUNING)) {
        DashboardLayoutStore_save(previous);
        return false;
    }
    UiManager_setDashboardConfiguration(model.dashboard);
    return true;
}

bool selectDashboardForActiveModel(uint8_t dashboardIndex) {
    DashboardLayoutSchema1 layout;
    if (!DashboardLayoutStore_load(layout)) {
        DashboardLayout_makeClassic(layout);
    }
    if (!DashboardLayout_isPageEnabled(layout, dashboardIndex)) return false;

    ModelConfig model;
    uint8_t modelIndex = 1;
    if (!SharedState_getActiveModel(model, modelIndex, 0)) return false;
    model.dashboard.activeDashboard = dashboardIndex;
    if (!ModelManager_commitActiveModel(
            modelIndex, model, ACTIVE_MODEL_COMMIT_LIVE_TUNING)) return false;
    UiManager_setDashboardConfiguration(model.dashboard);
    return true;
}

void decodeCommand() {
    importText[importLength] = '\0';
    char *command = importText + strlen(COMMAND_PREFIX);
    if (strcmp(command, "HELLO") == 0) {
        sendReady();
        return;
    }
    if (strcmp(command, "DASHBOARD:GET") == 0) {
        sendDashboardLayout();
        return;
    }
    if (strncmp(command, "DASHBOARD:SET:", 14) == 0) {
        DashboardTransferEnvelope &envelope = dashboardEnvelopeScratch;
        const char *hex = command + 14;
        const bool okay = decodeDashboardEnvelopeHex(
                hex, strlen(hex), envelope) &&
            saveDashboardLayout(envelope);
        Serial.printf("%s%s:DASHBOARD\n",
            COMMAND_PREFIX, okay ? "OK" : "ERR");
        snprintf(statusText, sizeof(statusText), "%s",
            okay ? "DASHBOARD SAVED FROM COMPANION" :
                   "COMPANION DASHBOARD REJECTED");
        redraw();
        return;
    }
    if (strncmp(command, "DASHBOARD:USE:", 14) == 0) {
        int requested = 0;
        const bool okay = parseIndex(
                command + 14,
                DASHBOARD_CLASSIC_PAGE_INDEX,
                DASHBOARD_MAX_PAGES - 1,
                requested) &&
            selectDashboardForActiveModel((uint8_t)requested);
        Serial.printf("%s%s:DASHBOARD:USE:%d\n",
            COMMAND_PREFIX, okay ? "OK" : "ERR", requested);
        snprintf(statusText, sizeof(statusText), "%s",
            okay ? "DASHBOARD SELECTED FOR ACTIVE MODEL" :
                   "DASHBOARD SELECTION REJECTED");
        redraw();
        return;
    }
    if (strcmp(command, "EXPORT:ALL") == 0) {
        exportNextSlot = 1;
        exportLastSlot = ModelManager_getModelCount();
        Serial.printf("%sBEGIN:EXPORT:%u\n", COMMAND_PREFIX, exportLastSlot);
        return;
    }
    if (strncmp(command, "EXPORT:", 7) == 0) {
        int requested = 0;
        if (!parseIndex(
                command + 7, 1, ModelManager_getModelCount(), requested)) {
            Serial.printf("%sERR:EXPORT:RANGE\n", COMMAND_PREFIX);
            return;
        }
        if (writeSlotEnvelope((uint8_t)requested)) {
            Serial.printf("%sDONE:EXPORT:1\n", COMMAND_PREFIX);
        }
        return;
    }
    if (strncmp(command, "IMPORT:", 7) == 0) {
        char *separator = strchr(command + 7, ':');
        if (separator == nullptr) {
            Serial.printf("%sERR:IMPORT:FORMAT\n", COMMAND_PREFIX);
            return;
        }
        *separator = '\0';
        int requested = 0;
        const char *hex = separator + 1;
        TransferEnvelope &envelope = envelopeScratch;
        stateCleanupFailed = false;
        const bool okay = parseIndex(
                command + 7, 1, MODEL_COUNT_MAX, requested) &&
            decodeEnvelopeHex(hex, strlen(hex), envelope) &&
            importSlot((uint8_t)requested, envelope);
        Serial.printf(
            "%s%s:IMPORT:%d\n",
            COMMAND_PREFIX,
            okay ? "OK" : "ERR",
            requested
        );
        snprintf(statusText, sizeof(statusText), "%s",
            stateCleanupFailed ? "IMPORTED; MODEL STATE RESET FAILED" :
            okay ? "MODEL IMPORTED FROM COMPANION" :
                   "COMPANION MODEL IMPORT REJECTED");
        redraw();
        return;
    }
    if (strncmp(command, "SET_COUNT:", 10) == 0) {
        int requested = 0;
        const uint8_t activeIndex =
            ModelManager_getPersistedActiveModelIndex();
        const uint8_t current = ModelManager_getModelCount();
        const bool okay = parseIndex(
                command + 10, activeIndex, current, requested) &&
            ModelManager_truncateModelCollection((uint8_t)requested);
        Serial.printf(
            "%s%s:SET_COUNT:%d\n",
            COMMAND_PREFIX,
            okay ? "OK" : "ERR",
            requested
        );
        return;
    }
    Serial.printf("%sERR:UNKNOWN_COMMAND\n", COMMAND_PREFIX);
}

void activate(int row) {
    if (row != 1) restoreConfirm = false;
    if (row == 0) backupCurrent();
    else if (row == 1) restoreBackup();
    else if (row == 2) exportCurrent();
    else if (row == 3) {
        if (importing) stopImport("IMPORT CANCELLED");
        else startImport();
    }
}

}  // namespace

void ModelTransferManager_begin(
    ModelTransferManager_NavigateFn navigateCallback,
    ModelTransferManager_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

bool ModelTransferManager_openFromTransmitterList(int itemIndex) {
    if (itemIndex != TX_MENU_MODEL_TRANSFER) return false;
    selected = 0;
    restoreConfirm = false;
    snprintf(statusText, sizeof(statusText), "READY");
    exportNextSlot = 0;
    exportLastSlot = 0;
    navigate(SCREEN_TX_MODEL_TRANSFER);
    return true;
}

bool ModelTransferManager_ownsScreen(UiScreen screen) {
    return screen == SCREEN_TX_MODEL_TRANSFER;
}

void ModelTransferManager_render() {
    static char labels[ITEM_COUNT][44];
    static const char *items[ITEM_COUNT];
    snprintf(labels[0], sizeof(labels[0]), "BACKUP ACTIVE MODEL");
    snprintf(labels[1], sizeof(labels[1]), "RESTORE BACKUP  %s",
        backupAvailable() ? "READY" : "EMPTY");
    snprintf(labels[2], sizeof(labels[2]), "EXPORT TO USB SERIAL");
    snprintf(labels[3], sizeof(labels[3]), "%s",
        importing ? "CANCEL USB IMPORT" : "IMPORT FROM USB SERIAL");
    for (int row = 0; row < ITEM_COUNT; row++) items[row] = labels[row];
    UiManager_showMenuList(
        "MODEL TRANSFER", "VERSIONED / CHECKSUM VERIFIED",
        items, ITEM_COUNT, selected, statusText);
}

void ModelTransferManager_update(UiScreen currentScreen) {
    const bool modelTransferScreen =
        currentScreen == SCREEN_TX_MODEL_TRANSFER;
    if (!modelTransferScreen) {
        exportNextSlot = 0;
        exportLastSlot = 0;
    }
    if (modelTransferScreen && exportNextSlot != 0) {
        const uint8_t slot = exportNextSlot++;
        const bool written = writeSlotEnvelope(slot);
        if (written && exportNextSlot > exportLastSlot) {
            Serial.printf("%sDONE:EXPORT:%u\n",
                COMMAND_PREFIX, exportLastSlot);
            exportNextSlot = 0;
            exportLastSlot = 0;
        }
    }
    if (Serial.available() <= 0 || !ensureImportBuffer()) return;
    while (Serial.available() > 0) {
        const char value = (char)Serial.read();
        if (value == '\r') continue;
        if (value == '\n') {
            if (importLength > 0) {
                importText[importLength] = '\0';
                if (HardwareProvisioningManager_handleSerialLine(importText)) {
                    importLength = 0;
                    if (!modelTransferScreen) releaseImportBuffer();
                } else if (modelTransferScreen && strncmp(
                        importText,
                        COMMAND_PREFIX,
                        strlen(COMMAND_PREFIX)) == 0) {
                    decodeCommand();
                    importLength = 0;
                } else if (modelTransferScreen && importing) {
                    decodeImport();
                } else {
                    importLength = 0;
                }
            }
            return;
        }
        if (importLength + 1 >= IMPORT_CAPACITY) {
            if (modelTransferScreen) {
                stopImport("MODEL IMPORT LINE TOO LONG");
            } else {
                importLength = 0;
                releaseImportBuffer();
            }
            return;
        }
        importText[importLength++] = value;
    }
}

void ModelTransferManager_handleBack() {
    if (importing) stopImport("IMPORT CANCELLED");
    releaseImportBuffer();
    exportNextSlot = 0;
    exportLastSlot = 0;
    navigate(SCREEN_SETTINGS_TRANSMITTER);
}

void ModelTransferManager_handleInput(
    bool left, bool right, bool up, bool down, bool mid
) {
    if (left) { ModelTransferManager_handleBack(); return; }
    if (up) selected = selected <= 0 ? ITEM_COUNT - 1 : selected - 1;
    else if (down) selected = selected >= ITEM_COUNT - 1 ? 0 : selected + 1;
    else if (right || mid) { activate(selected); return; }
    else return;
    restoreConfirm = false;
    redraw();
}

void ModelTransferManager_handleTouch(int action) {
    if (action < 0 || action >= ITEM_COUNT) return;
    selected = action;
    activate(selected);
}

void ModelTransferManager_handleFocus(int itemIndex) {
    if (itemIndex >= 0 && itemIndex < ITEM_COUNT) {
        selected = itemIndex;
        restoreConfirm = false;
    }
}

bool ModelTransferManager_clearStoredBackup() {
    Preferences preferences;
    if (!preferences.begin(TRANSFER_NAMESPACE, false)) return false;
    const bool cleared = preferences.clear();
    preferences.end();
    return cleared;
}
