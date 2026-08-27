#include "TouchControlManager.h"

#include <Preferences.h>
#include <string.h>

#include "Config.h"
#include "Debug.h"
#include "ModelManager.h"
#include "RadioInputMap.h"
#include "SharedState.h"
#include "SourceTxStorage.h"
#include "StorageHealth.h"

namespace {

constexpr uint32_t STORAGE_MAGIC = 0x53545854UL;  // 'STXT'
constexpr uint8_t STORAGE_VERSION = 1;
const char *NVS_NAMESPACE = "rctx";
constexpr uint32_t DELETE_MAGIC = 0x54445458UL;  // 'TDTX'
constexpr uint8_t DELETE_VERSION = 1;
constexpr char DELETE_MARKER_KEY[] = "touchDelTxn";
constexpr char DELETE_MARKER_BACKUP_KEY[] = "touchDelTxnB";
constexpr char DELETE_DONE_KEY[] = "touchDelDone";

struct StoredLayout {
    uint32_t magic;
    uint8_t version;
    TouchControlLayout layout;
    uint32_t checksum;
};

struct TouchDeleteMarker {
    uint32_t magic = DELETE_MAGIC;
    uint8_t version = DELETE_VERSION;
    uint32_t transactionId = 0;
    uint8_t deletedIndex = 0;
    uint8_t previousCount = 0;
    uint8_t nextDestination = 0;
    bool tailRemoved = false;
};

TouchControlLayout activeLayout;
uint8_t activeModelIndex = 1;
uint8_t controlStates[TOUCH_CONTROL_COUNT] = {0};
int touchRaw[RADIO_INPUT_SLOT_COUNT] = {0};

uint32_t checksum(const TouchControlLayout &layout) {
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&layout);
    uint32_t value = 0;
    for (size_t i = 0; i < sizeof(layout); i++) value = value * 31U + bytes[i];
    return value;
}

void buildKey(uint8_t modelIndex, char *key, size_t size) {
    snprintf(key, size, "touch%02u", modelIndex);
}

void buildBackupKey(uint8_t modelIndex, char *key, size_t size) {
    snprintf(key, size, "touchB%02u", modelIndex);
}

bool validStored(const StoredLayout &stored) {
    return stored.magic == STORAGE_MAGIC &&
        stored.version == STORAGE_VERSION &&
        stored.checksum == checksum(stored.layout);
}

TouchControlLayout emptyLayout() {
    TouchControlLayout layout = {};
    for (uint8_t i = 0; i < TOUCH_CONTROL_COUNT; i++) {
        layout.controls[i].enabled = false;
        layout.controls[i].inputSlot = i;
        layout.controls[i].type = TOUCH_CONTROL_MOMENTARY;
    }
    return layout;
}

bool sanitizeLayout(TouchControlLayout &layout) {
    bool changed = false;
    bool usedSlots[RADIO_INPUT_SLOT_COUNT] = {false};
    for (uint8_t index = 0; index < TOUCH_CONTROL_COUNT; index++) {
        TouchControlConfig &control = layout.controls[index];
        const bool validType =
            (int)control.type >= (int)TOUCH_CONTROL_MOMENTARY &&
            (int)control.type <= (int)TOUCH_CONTROL_TOGGLE_3POS;
        const bool valid = control.enabled && validType &&
            control.inputSlot < RADIO_INPUT_SLOT_COUNT &&
            !usedSlots[control.inputSlot];
        if (!valid) {
            if (control.enabled || control.inputSlot != index ||
                control.type != TOUCH_CONTROL_MOMENTARY) {
                changed = true;
            }
            control.enabled = false;
            control.inputSlot = index;
            control.type = TOUCH_CONTROL_MOMENTARY;
            continue;
        }
        usedSlots[control.inputSlot] = true;
    }
    return changed;
}

bool saveLayoutForModel(
    uint8_t modelIndex,
    const TouchControlLayout &layout
) {
    StoredLayout stored = {};
    stored.magic = STORAGE_MAGIC;
    stored.version = STORAGE_VERSION;
    stored.layout = layout;
#if defined(__GNUC__)
    __builtin_clear_padding(&stored.layout);
#endif
    stored.checksum = checksum(stored.layout);
    char key[12];
    char backupKey[12];
    buildKey(modelIndex, key, sizeof(key));
    buildBackupKey(modelIndex, backupKey, sizeof(backupKey));
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, NVS_NAMESPACE, false
        )) {
        StorageHealth_noteWriteFailure();
        return false;
    }

    StoredLayout previous = {};
    const bool previousValid = preferences.isKey(key) &&
        preferences.getBytesLength(key) == sizeof(previous) &&
        preferences.getBytes(key, &previous, sizeof(previous)) ==
            sizeof(previous) &&
        validStored(previous);
    if (
        previousValid &&
        memcmp(&previous.layout, &stored.layout, sizeof(stored.layout)) == 0
    ) {
        preferences.end();
        return true;
    }
    const StoredLayout &recovery = previousValid ? previous : stored;
    if (preferences.putBytes(backupKey, &recovery, sizeof(recovery)) !=
        sizeof(recovery)) {
        preferences.end();
        StorageHealth_noteWriteFailure();
        return false;
    }

    bool ok = preferences.putBytes(key, &stored, sizeof(stored)) ==
        sizeof(stored);
    StoredLayout verify = {};
    ok = ok && preferences.getBytes(key, &verify, sizeof(verify)) ==
        sizeof(verify) && validStored(verify);
    preferences.end();
    if (ok) StorageHealth_noteWrite();
    else StorageHealth_noteWriteFailure();
    return ok;
}

bool saveLayout() {
    return saveLayoutForModel(activeModelIndex, activeLayout);
}

bool loadLayoutForModel(
    uint8_t modelIndex,
    TouchControlLayout &out
) {
    char key[12];
    char backupKey[12];
    buildKey(modelIndex, key, sizeof(key));
    buildBackupKey(modelIndex, backupKey, sizeof(backupKey));
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, NVS_NAMESPACE, true)) return false;
    StoredLayout stored = {};
    bool ok = preferences.isKey(key) &&
        preferences.getBytesLength(key) == sizeof(stored) &&
        preferences.getBytes(key, &stored, sizeof(stored)) == sizeof(stored) &&
        validStored(stored);
    if (!ok) {
        ok = preferences.isKey(backupKey) &&
            preferences.getBytesLength(backupKey) == sizeof(stored) &&
            preferences.getBytes(backupKey, &stored, sizeof(stored)) ==
                sizeof(stored) && validStored(stored);
    }
    preferences.end();
    if (!ok) return false;
    out = stored.layout;
    sanitizeLayout(out);
    return true;
}

bool clearLayoutForModel(uint8_t modelIndex) {
    char key[12];
    char backupKey[12];
    buildKey(modelIndex, key, sizeof(key));
    buildBackupKey(modelIndex, backupKey, sizeof(backupKey));
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, NVS_NAMESPACE, false)) return false;
    bool ok = true;
    if (preferences.isKey(key)) ok = preferences.remove(key) && ok;
    if (preferences.isKey(backupKey)) {
        ok = preferences.remove(backupKey) && ok;
    }
    preferences.end();
    return ok;
}

void loadLayout(uint8_t modelIndex) {
    activeLayout = emptyLayout();
    char key[12];
    char backupKey[12];
    buildKey(modelIndex, key, sizeof(key));
    buildBackupKey(modelIndex, backupKey, sizeof(backupKey));
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, NVS_NAMESPACE, true
        )) return;
    StoredLayout stored = {};
    const size_t primarySize = preferences.isKey(key)
        ? preferences.getBytesLength(key)
        : 0;
    bool ok = primarySize == sizeof(stored) &&
        preferences.getBytes(key, &stored, sizeof(stored)) == sizeof(stored) &&
        validStored(stored);
    if (!ok && preferences.isKey(backupKey) &&
        preferences.getBytesLength(backupKey) == sizeof(stored)) {
        ok = preferences.getBytes(backupKey, &stored, sizeof(stored)) ==
            sizeof(stored) && validStored(stored);
        if (ok) {
            StorageHealth_noteRecovery();
            DEBUG_PRINTF("[TOUCH] Recovered layout for model %u\n", modelIndex);
        }
    }
    preferences.end();
    if (ok) {
        StorageHealth_noteRead();
        activeLayout = stored.layout;
        if (sanitizeLayout(activeLayout)) saveLayout();
    } else if (primarySize != 0) {
        StorageHealth_noteValidationFailure();
    }
}

RadioInputFunction functionFor(TouchControlType type) {
    if (type == TOUCH_CONTROL_TOGGLE_2POS) return RADIO_INPUT_SWITCH_2POS;
    if (type == TOUCH_CONTROL_TOGGLE_3POS) {
        return RADIO_INPUT_SWITCH_3POS_ANALOG;
    }
    return RADIO_INPUT_BUTTON;
}

bool functionCompatibleWithTouchType(
    TouchControlType type,
    RadioInputFunction function
) {
    if (type == TOUCH_CONTROL_MOMENTARY) {
        return function == RADIO_INPUT_BUTTON ||
            function == RADIO_INPUT_THROTTLE_HOLD_BUTTON ||
            function == RADIO_INPUT_DRIVE_MODE_BUTTON ||
            function == RADIO_INPUT_BRAKE_ABS_BUTTON;
    }
    if (type == TOUCH_CONTROL_TOGGLE_3POS) {
        return function == RADIO_INPUT_SWITCH_3POS_ANALOG ||
            function == RADIO_INPUT_DRIVE_MODE_3POS_ANALOG;
    }
    return function == RADIO_INPUT_SWITCH_2POS;
}

int defaultRaw(TouchControlType type) {
    (void)type;
    return 0;
}

void resetRuntime() {
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        __atomic_store_n(&touchRaw[slot], ADC_MAX_VALUE / 2, __ATOMIC_RELAXED);
    }
    for (uint8_t control = 0; control < TOUCH_CONTROL_COUNT; control++) {
        controlStates[control] = 0;
        if (!activeLayout.controls[control].enabled) continue;
        const uint8_t slot = activeLayout.controls[control].inputSlot;
        if (slot < RADIO_INPUT_SLOT_COUNT) {
            __atomic_store_n(
                &touchRaw[slot],
                defaultRaw(activeLayout.controls[control].type),
                __ATOMIC_RELAXED
            );
        }
    }
}

bool slotUsed(uint8_t inputSlot) {
    for (uint8_t control = 0; control < TOUCH_CONTROL_COUNT; control++) {
        if (activeLayout.controls[control].enabled &&
            activeLayout.controls[control].inputSlot == inputSlot) return true;
    }
    return false;
}

int firstFreeControl() {
    for (uint8_t i = 0; i < TOUCH_CONTROL_COUNT; i++) {
        if (!activeLayout.controls[i].enabled) return i;
    }
    return -1;
}

int firstAvailableSlot(const RadioControlSettings &inputs) {
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        if (!slotUsed(slot) &&
            inputs.inputs[slot].gpio == RADIO_INPUT_GPIO_TOUCH) return slot;
    }
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        if (!slotUsed(slot) && inputs.inputs[slot].gpio < 0 &&
            inputs.inputs[slot].gpio != RADIO_INPUT_GPIO_TOUCH &&
            inputs.inputs[slot].function == RADIO_INPUT_DISABLED) return slot;
    }
    return -1;
}

void configureTouchInput(
    RadioInputSlotSettings &input,
    TouchControlType type
) {
    input.gpio = RADIO_INPUT_GPIO_TOUCH;
    input.secondaryGpio = -1;
    input.function = functionFor(type);
    input.minimum = 0;
    input.center = ADC_MAX_VALUE / 2;
    input.maximum = ADC_MAX_VALUE;
    input.deadZonePercent = 0;
    input.calibratedInverted = false;
}

bool commitConfiguration(
    const RadioControlSettings &previousInputs,
    const RadioControlSettings &nextInputs,
    const ModelConfig &previousModel,
    const ModelConfig &nextModel,
    const TouchControlLayout &previousLayout,
    const TouchControlLayout &nextLayout,
    uint8_t modelIndex
) {
    bool layoutStored = false;
    activeLayout = nextLayout;

    const bool configurationStored =
        ModelManager_commitControlConfiguration(
            modelIndex,
            nextModel,
            nextInputs
        );
    if (configurationStored) {
        layoutStored = saveLayout();
    }
    if (configurationStored && layoutStored) {
        resetRuntime();
        return true;
    }

    activeLayout = previousLayout;
    bool restored = true;
    if (configurationStored) {
        restored = saveLayout() && restored;
        restored = ModelManager_commitControlConfiguration(
            modelIndex,
            previousModel,
            previousInputs
        ) && restored;
    }
    if (!restored) {
        DEBUG_PRINTLN("[TOUCH] Configuration rollback incomplete");
    }
    resetRuntime();
    return false;
}

bool validDeleteMarker(const TouchDeleteMarker &marker) {
    return marker.magic == DELETE_MAGIC &&
        marker.version == DELETE_VERSION &&
        marker.transactionId != 0 &&
        marker.deletedIndex >= 1 &&
        marker.previousCount >= 2 &&
        marker.deletedIndex <= marker.previousCount &&
        marker.nextDestination >= marker.deletedIndex &&
        marker.nextDestination <= marker.previousCount;
}

bool readDeleteMarkerAt(
    Preferences &preferences,
    const char *key,
    TouchDeleteMarker &marker
) {
    return preferences.isKey(key) &&
        preferences.getBytesLength(key) == sizeof(marker) &&
        preferences.getBytes(key, &marker, sizeof(marker)) == sizeof(marker) &&
        validDeleteMarker(marker);
}

bool readDeleteMarker(
    uint32_t &completedTransaction,
    TouchDeleteMarker &marker,
    bool &markerValid
) {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, NVS_NAMESPACE, false)) return false;
    completedTransaction = preferences.getUInt(DELETE_DONE_KEY, 0);
    markerValid = readDeleteMarkerAt(
        preferences,
        DELETE_MARKER_KEY,
        marker
    ) || readDeleteMarkerAt(
        preferences,
        DELETE_MARKER_BACKUP_KEY,
        marker
    );
    preferences.end();
    return true;
}

bool writeDeleteMarker(const TouchDeleteMarker &marker) {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, NVS_NAMESPACE, false)) return false;
    TouchDeleteMarker previous = {};
    const bool havePrevious = readDeleteMarkerAt(
        preferences,
        DELETE_MARKER_KEY,
        previous
    );
    const TouchDeleteMarker &recovery = havePrevious ? previous : marker;
    bool ok = preferences.putBytes(
        DELETE_MARKER_BACKUP_KEY,
        &recovery,
        sizeof(recovery)
    ) == sizeof(recovery);
    ok = ok && preferences.putBytes(
        DELETE_MARKER_KEY,
        &marker,
        sizeof(marker)
    ) == sizeof(marker);
    TouchDeleteMarker verify = {};
    ok = ok && preferences.getBytes(
        DELETE_MARKER_KEY,
        &verify,
        sizeof(verify)
    ) == sizeof(verify) &&
        verify.magic == marker.magic &&
        verify.version == marker.version &&
        verify.transactionId == marker.transactionId &&
        verify.deletedIndex == marker.deletedIndex &&
        verify.previousCount == marker.previousCount &&
        verify.nextDestination == marker.nextDestination &&
        verify.tailRemoved == marker.tailRemoved;
    preferences.end();
    return ok;
}

bool finishDeleteTransaction(uint32_t transactionId) {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, NVS_NAMESPACE, false)) return false;
    bool ok = preferences.putUInt(DELETE_DONE_KEY, transactionId) ==
        sizeof(transactionId);
    ok = ok && preferences.getUInt(DELETE_DONE_KEY, 0) == transactionId;
    if (ok && preferences.isKey(DELETE_MARKER_KEY)) {
        ok = preferences.remove(DELETE_MARKER_KEY);
    }
    if (ok && preferences.isKey(DELETE_MARKER_BACKUP_KEY)) {
        ok = preferences.remove(DELETE_MARKER_BACKUP_KEY);
    }
    preferences.end();
    return ok;
}

}  // namespace

void TouchControlManager_begin() {
    ModelConfig model;
    uint8_t modelIndex = 1;
    SharedState_getActiveModel(model, modelIndex, 0);
    TouchControlManager_setActiveModel(modelIndex);
    DEBUG_PRINTLN("[SYSTEM] TouchControlManager ready");
}

void TouchControlManager_setActiveModel(uint8_t modelIndex) {
    activeModelIndex = constrain(modelIndex, 1, MODEL_COUNT_MAX);
    loadLayout(activeModelIndex);
    TouchControlManager_reconcile();
    resetRuntime();
}

TouchControlLayout TouchControlManager_layout() {
    return activeLayout;
}

uint8_t TouchControlManager_count() {
    uint8_t count = 0;
    for (const TouchControlConfig &control : activeLayout.controls) {
        if (control.enabled) count++;
    }
    return count;
}

bool TouchControlManager_add(TouchControlType type) {
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        if (TouchControlManager_canUseOutputChannel(channel)) {
            return TouchControlManager_addAtOutputChannel(type, channel);
        }
    }
    return false;
}

bool TouchControlManager_canUseOutputChannel(uint8_t outputChannel) {
    if (outputChannel >= CRSF_CHANNEL_COUNT || firstFreeControl() < 0) {
        return false;
    }
    const RadioControlSettings inputs =
        ModelManager_getRadioControlSettings();
    if (firstAvailableSlot(inputs) < 0) return false;

    ModelConfig model;
    uint8_t index = activeModelIndex;
    return SharedState_getActiveModel(model, index, 0) &&
        model.channels[outputChannel].source == SRC_NONE;
}

bool TouchControlManager_addAtOutputChannel(
    TouchControlType type,
    uint8_t outputChannel
) {
    if ((int)type < (int)TOUCH_CONTROL_MOMENTARY ||
        (int)type > (int)TOUCH_CONTROL_TOGGLE_3POS ||
        outputChannel >= CRSF_CHANNEL_COUNT) return false;
    const int controlIndex = firstFreeControl();
    RadioControlSettings inputs = ModelManager_getRadioControlSettings();
    const int inputSlot = firstAvailableSlot(inputs);
    if (controlIndex < 0 || inputSlot < 0) {
        return false;
    }

    ModelConfig model;
    uint8_t index = activeModelIndex;
    if (!SharedState_getActiveModel(model, index, 0) ||
        model.channels[outputChannel].source != SRC_NONE) return false;

    const RadioControlSettings previousInputs = inputs;
    const ModelConfig previousModel = model;
    const TouchControlLayout previousLayout = activeLayout;
    TouchControlLayout nextLayout = activeLayout;
    TouchControlConfig &control = nextLayout.controls[controlIndex];
    control.enabled = true;
    control.inputSlot = (uint8_t)inputSlot;
    control.type = type;
    configureTouchInput(inputs.inputs[inputSlot], type);
    model.channels[outputChannel].source =
        RadioInputMap_slotToSource((uint8_t)inputSlot);
    return commitConfiguration(
        previousInputs,
        inputs,
        previousModel,
        model,
        previousLayout,
        nextLayout,
        index
    );
}

int8_t TouchControlManager_outputChannel(uint8_t controlIndex) {
    if (controlIndex >= TOUCH_CONTROL_COUNT ||
        !activeLayout.controls[controlIndex].enabled) return -1;
    const uint8_t slot = activeLayout.controls[controlIndex].inputSlot;
    if (slot >= RADIO_INPUT_SLOT_COUNT) return -1;

    ModelConfig model;
    uint8_t index = activeModelIndex;
    if (!SharedState_getActiveModel(model, index, 0)) return -1;
    const ChannelSource source = RadioInputMap_slotToSource(slot);
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        if (model.channels[channel].source == source) return channel;
    }
    return -1;
}

bool TouchControlManager_remove(uint8_t controlIndex) {
    if (controlIndex >= TOUCH_CONTROL_COUNT ||
        !activeLayout.controls[controlIndex].enabled) return false;
    const TouchControlLayout previousLayout = activeLayout;
    const uint8_t slot = activeLayout.controls[controlIndex].inputSlot;
    RadioControlSettings inputs = ModelManager_getRadioControlSettings();
    const RadioControlSettings previousInputs = inputs;
    if (slot < RADIO_INPUT_SLOT_COUNT &&
        inputs.inputs[slot].gpio == RADIO_INPUT_GPIO_TOUCH) {
        inputs.inputs[slot] = RadioInputSlotSettings();
    }
    ModelConfig model;
    uint8_t index = activeModelIndex;
    if (!SharedState_getActiveModel(model, index, 0)) return false;
    const ModelConfig previousModel = model;
    const ChannelSource source = RadioInputMap_slotToSource(slot);
    for (ChannelConfig &channel : model.channels) {
        if (channel.source == source) channel.source = SRC_NONE;
    }
    TouchControlLayout nextLayout = activeLayout;
    nextLayout.controls[controlIndex] = TouchControlConfig();
    return commitConfiguration(
        previousInputs,
        inputs,
        previousModel,
        model,
        previousLayout,
        nextLayout,
        index
    );
}

bool TouchControlManager_clear() {
    if (TouchControlManager_count() == 0) return true;

    RadioControlSettings inputs = ModelManager_getRadioControlSettings();
    const RadioControlSettings previousInputs = inputs;
    ModelConfig model;
    uint8_t index = activeModelIndex;
    if (!SharedState_getActiveModel(model, index, 0)) return false;
    const ModelConfig previousModel = model;

    for (uint8_t control = 0; control < TOUCH_CONTROL_COUNT; control++) {
        if (!activeLayout.controls[control].enabled) continue;
        const uint8_t slot = activeLayout.controls[control].inputSlot;
        if (slot >= RADIO_INPUT_SLOT_COUNT) continue;
        if (inputs.inputs[slot].gpio == RADIO_INPUT_GPIO_TOUCH) {
            inputs.inputs[slot] = RadioInputSlotSettings();
        }
        const ChannelSource source = RadioInputMap_slotToSource(slot);
        for (ChannelConfig &channel : model.channels) {
            if (channel.source == source) channel.source = SRC_NONE;
        }
    }

    const TouchControlLayout previousLayout = activeLayout;
    const TouchControlLayout nextLayout = emptyLayout();
    return commitConfiguration(
        previousInputs,
        inputs,
        previousModel,
        model,
        previousLayout,
        nextLayout,
        index
    );
}

bool TouchControlManager_onModelReplaced(uint8_t modelIndex) {
    if (modelIndex < 1 || modelIndex > MODEL_COUNT_MAX) return false;
    if (!clearLayoutForModel(modelIndex)) return false;
    if (modelIndex == activeModelIndex) {
        activeLayout = emptyLayout();
        resetRuntime();
    }
    return true;
}

void TouchControlManager_reconcile() {
    RadioControlSettings inputs = ModelManager_getRadioControlSettings();
    const RadioControlSettings previousInputs = inputs;
    const TouchControlLayout previousLayout = activeLayout;
    bool layoutChanged = false;
    bool inputsChanged = false;
    for (uint8_t control = 0; control < TOUCH_CONTROL_COUNT; control++) {
        const TouchControlConfig &config = activeLayout.controls[control];
        if (!config.enabled) continue;
        if (config.inputSlot >= RADIO_INPUT_SLOT_COUNT) {
            activeLayout.controls[control] = TouchControlConfig();
            layoutChanged = true;
            continue;
        }
        RadioInputSlotSettings &input = inputs.inputs[config.inputSlot];
        if (input.gpio >= 0 && input.gpio != RADIO_INPUT_GPIO_TOUCH) {
            activeLayout.controls[control] = TouchControlConfig();
            layoutChanged = true;
            continue;
        }
        if (input.gpio != RADIO_INPUT_GPIO_TOUCH ||
            !functionCompatibleWithTouchType(config.type, input.function)) {
            configureTouchInput(input, config.type);
            inputsChanged = true;
        }
    }
    if (inputsChanged && !ModelManager_saveRadioControlSettings(inputs)) {
        activeLayout = previousLayout;
        DEBUG_PRINTLN("[TOUCH] Input reconciliation save failed");
        return;
    }
    if (layoutChanged && !saveLayout()) {
        activeLayout = previousLayout;
        if (inputsChanged) {
            ModelManager_saveRadioControlSettings(previousInputs);
        }
        DEBUG_PRINTLN("[TOUCH] Layout reconciliation save failed");
    }
}

bool TouchControlManager_applyModelDeletion(
    uint8_t deletedIndex,
    uint8_t previousCount,
    uint32_t transactionId
) {
    if (transactionId == 0 || previousCount < 2 ||
        deletedIndex < 1 || deletedIndex > previousCount) return false;

    uint32_t completed = 0;
    TouchDeleteMarker marker = {};
    bool markerValid = false;
    if (!readDeleteMarker(completed, marker, markerValid)) return false;
    if (completed == transactionId) {
        return finishDeleteTransaction(transactionId);
    }
    if (markerValid) {
        if (marker.transactionId != transactionId ||
            marker.deletedIndex != deletedIndex ||
            marker.previousCount != previousCount) return false;
    } else {
        marker.transactionId = transactionId;
        marker.deletedIndex = deletedIndex;
        marker.previousCount = previousCount;
        marker.nextDestination = deletedIndex;
        if (!writeDeleteMarker(marker)) return false;
    }

    while (marker.nextDestination < previousCount) {
        const uint8_t destination = marker.nextDestination;
        TouchControlLayout shifted = {};
        const uint8_t source = destination + 1;
        const bool ok = loadLayoutForModel(source, shifted)
            ? saveLayoutForModel(destination, shifted)
            : clearLayoutForModel(destination);
        if (!ok) return false;
        marker.nextDestination++;
        if (!writeDeleteMarker(marker)) return false;
    }
    if (!marker.tailRemoved) {
        if (!clearLayoutForModel(previousCount)) return false;
        marker.tailRemoved = true;
        if (!writeDeleteMarker(marker)) return false;
    }
    if (!finishDeleteTransaction(transactionId)) return false;

    if (activeModelIndex >= deletedIndex) {
        activeModelIndex = activeModelIndex > deletedIndex
            ? activeModelIndex - 1
            : deletedIndex < previousCount
                ? deletedIndex
                : previousCount - 1;
        loadLayout(activeModelIndex);
        resetRuntime();
    }
    return true;
}

void TouchControlManager_setMomentary(uint8_t controlIndex, bool pressed) {
    if (controlIndex >= TOUCH_CONTROL_COUNT) return;
    const TouchControlConfig &control = activeLayout.controls[controlIndex];
    if (!control.enabled || control.type != TOUCH_CONTROL_MOMENTARY ||
        control.inputSlot >= RADIO_INPUT_SLOT_COUNT) return;
    controlStates[controlIndex] = pressed ? 1 : 0;
    __atomic_store_n(
        &touchRaw[control.inputSlot],
        pressed ? ADC_MAX_VALUE : 0,
        __ATOMIC_RELAXED
    );
}

void TouchControlManager_releaseMomentary() {
    for (uint8_t index = 0; index < TOUCH_CONTROL_COUNT; index++) {
        if (activeLayout.controls[index].enabled &&
            activeLayout.controls[index].type == TOUCH_CONTROL_MOMENTARY) {
            TouchControlManager_setMomentary(index, false);
        }
    }
}

void TouchControlManager_toggle2Pos(uint8_t controlIndex) {
    if (controlIndex >= TOUCH_CONTROL_COUNT) return;
    const TouchControlConfig &control = activeLayout.controls[controlIndex];
    if (!control.enabled || control.type != TOUCH_CONTROL_TOGGLE_2POS ||
        control.inputSlot >= RADIO_INPUT_SLOT_COUNT) return;
    controlStates[controlIndex] = controlStates[controlIndex] == 0 ? 1 : 0;
    __atomic_store_n(
        &touchRaw[control.inputSlot],
        controlStates[controlIndex] ? ADC_MAX_VALUE : 0,
        __ATOMIC_RELAXED
    );
}

void TouchControlManager_set3Pos(uint8_t controlIndex, uint8_t position) {
    if (controlIndex >= TOUCH_CONTROL_COUNT || position > 2) return;
    const TouchControlConfig &control = activeLayout.controls[controlIndex];
    if (!control.enabled || control.type != TOUCH_CONTROL_TOGGLE_3POS ||
        control.inputSlot >= RADIO_INPUT_SLOT_COUNT) return;
    controlStates[controlIndex] = position;
    const int raw = position == 0 ? 0
        : position == 1 ? ADC_MAX_VALUE / 2
        : ADC_MAX_VALUE;
    __atomic_store_n(&touchRaw[control.inputSlot], raw, __ATOMIC_RELAXED);
}

uint8_t TouchControlManager_state(uint8_t controlIndex) {
    return controlIndex < TOUCH_CONTROL_COUNT ? controlStates[controlIndex] : 0;
}

int TouchControlManager_rawForInputSlot(uint8_t inputSlot) {
    return inputSlot < RADIO_INPUT_SLOT_COUNT
        ? __atomic_load_n(&touchRaw[inputSlot], __ATOMIC_RELAXED)
        : ADC_MAX_VALUE / 2;
}

const char *TouchControlManager_typeName(TouchControlType type) {
    if (type == TOUCH_CONTROL_TOGGLE_2POS) return "2-POS";
    if (type == TOUCH_CONTROL_TOGGLE_3POS) return "3-POS";
    return "BUTTON";
}
