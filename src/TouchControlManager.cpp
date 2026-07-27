#include "TouchControlManager.h"

#include <Preferences.h>
#include <string.h>

#include "Config.h"
#include "Debug.h"
#include "ModelManager.h"
#include "RadioInputMap.h"
#include "SharedState.h"
#include "StorageHealth.h"

namespace {

constexpr uint32_t STORAGE_MAGIC = 0x53545854UL;  // 'STXT'
constexpr uint8_t STORAGE_VERSION = 1;
const char *NVS_NAMESPACE = "rctx";

struct StoredLayout {
    uint32_t magic;
    uint8_t version;
    TouchControlLayout layout;
    uint32_t checksum;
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

bool saveLayout() {
    StoredLayout stored = {};
    stored.magic = STORAGE_MAGIC;
    stored.version = STORAGE_VERSION;
    stored.layout = activeLayout;
    stored.checksum = checksum(stored.layout);
    char key[12];
    char backupKey[12];
    buildKey(activeModelIndex, key, sizeof(key));
    buildBackupKey(activeModelIndex, backupKey, sizeof(backupKey));
    Preferences preferences;
    if (!preferences.begin(NVS_NAMESPACE, false)) {
        StorageHealth_noteWriteFailure();
        return false;
    }

    StoredLayout previous = {};
    const bool previousValid =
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

void loadLayout(uint8_t modelIndex) {
    activeLayout = emptyLayout();
    char key[12];
    char backupKey[12];
    buildKey(modelIndex, key, sizeof(key));
    buildBackupKey(modelIndex, backupKey, sizeof(backupKey));
    Preferences preferences;
    if (!preferences.begin(NVS_NAMESPACE, true)) return;
    StoredLayout stored = {};
    const size_t primarySize = preferences.getBytesLength(key);
    bool ok = primarySize == sizeof(stored) &&
        preferences.getBytes(key, &stored, sizeof(stored)) == sizeof(stored) &&
        validStored(stored);
    if (!ok && preferences.getBytesLength(backupKey) == sizeof(stored)) {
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
    if (type == TOUCH_CONTROL_TOGGLE_3POS) return RADIO_INPUT_SWITCH_3POS;
    return RADIO_INPUT_BUTTON;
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

bool inputSlotAvailable(
    const RadioControlSettings &inputs,
    uint8_t inputSlot
) {
    if (inputSlot >= RADIO_INPUT_SLOT_COUNT || slotUsed(inputSlot)) {
        return false;
    }
    const RadioInputSlotSettings &input = inputs.inputs[inputSlot];
    return input.gpio == RADIO_INPUT_GPIO_TOUCH ||
        (input.gpio < 0 && input.function == RADIO_INPUT_DISABLED);
}

void configureTouchInput(
    RadioInputSlotSettings &input,
    TouchControlType type
) {
    input.gpio = RADIO_INPUT_GPIO_TOUCH;
    input.function = functionFor(type);
    input.minimum = 0;
    input.center = ADC_MAX_VALUE / 2;
    input.maximum = ADC_MAX_VALUE;
    input.deadZonePercent = 0;
}

void bindOutputIfEmpty(ModelConfig &model, uint8_t inputSlot) {
    const ChannelSource source = RadioInputMap_slotToSource(inputSlot);
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        if (model.channels[channel].source == source) return;
    }
    if (inputSlot < CRSF_CHANNEL_COUNT &&
        model.channels[inputSlot].source == SRC_NONE) {
        model.channels[inputSlot].source = source;
        return;
    }
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        if (model.channels[channel].source == SRC_NONE) {
            model.channels[channel].source = source;
            return;
        }
    }
}

bool saveModel(ModelConfig &model, uint8_t index) {
    if (!ModelManager_saveModelToStorage(index, model)) return false;
    return SharedState_setActiveModel(model, index);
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
    RadioControlSettings inputs = ModelManager_getRadioControlSettings();
    const int slot = firstAvailableSlot(inputs);
    return slot >= 0 && TouchControlManager_addAtInputSlot(type, slot);
}

bool TouchControlManager_canUseInputSlot(uint8_t inputSlot) {
    return inputSlotAvailable(
        ModelManager_getRadioControlSettings(),
        inputSlot
    );
}

bool TouchControlManager_addAtInputSlot(
    TouchControlType type,
    uint8_t inputSlot
) {
    if ((int)type < (int)TOUCH_CONTROL_MOMENTARY ||
        (int)type > (int)TOUCH_CONTROL_TOGGLE_3POS) return false;
    const int controlIndex = firstFreeControl();
    RadioControlSettings inputs = ModelManager_getRadioControlSettings();
    if (controlIndex < 0 || !inputSlotAvailable(inputs, inputSlot)) {
        return false;
    }

    TouchControlConfig &control = activeLayout.controls[controlIndex];
    control.enabled = true;
    control.inputSlot = inputSlot;
    control.type = type;
    configureTouchInput(inputs.inputs[inputSlot], type);

    ModelConfig model;
    uint8_t index = activeModelIndex;
    if (!SharedState_getActiveModel(model, index, 0)) return false;
    bindOutputIfEmpty(model, inputSlot);
    if (!ModelManager_saveRadioControlSettings(inputs) ||
        !saveModel(model, index) || !saveLayout()) return false;
    resetRuntime();
    return true;
}

bool TouchControlManager_remove(uint8_t controlIndex) {
    if (controlIndex >= TOUCH_CONTROL_COUNT ||
        !activeLayout.controls[controlIndex].enabled) return false;
    const uint8_t slot = activeLayout.controls[controlIndex].inputSlot;
    RadioControlSettings inputs = ModelManager_getRadioControlSettings();
    if (slot < RADIO_INPUT_SLOT_COUNT &&
        inputs.inputs[slot].gpio == RADIO_INPUT_GPIO_TOUCH) {
        inputs.inputs[slot] = RadioInputSlotSettings();
    }
    ModelConfig model;
    uint8_t index = activeModelIndex;
    if (!SharedState_getActiveModel(model, index, 0)) return false;
    const ChannelSource source = RadioInputMap_slotToSource(slot);
    for (ChannelConfig &channel : model.channels) {
        if (channel.source == source) channel.source = SRC_NONE;
    }
    activeLayout.controls[controlIndex] = TouchControlConfig();
    if (!ModelManager_saveRadioControlSettings(inputs) ||
        !saveModel(model, index) || !saveLayout()) return false;
    resetRuntime();
    return true;
}

bool TouchControlManager_clear() {
    if (TouchControlManager_count() == 0) return true;

    RadioControlSettings inputs = ModelManager_getRadioControlSettings();
    ModelConfig model;
    uint8_t index = activeModelIndex;
    if (!SharedState_getActiveModel(model, index, 0)) return false;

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
    activeLayout = emptyLayout();
    const bool ok = ModelManager_saveRadioControlSettings(inputs) &&
        saveModel(model, index) && saveLayout();
    if (!ok) activeLayout = previousLayout;
    resetRuntime();
    return ok;
}

void TouchControlManager_reconcile() {
    RadioControlSettings inputs = ModelManager_getRadioControlSettings();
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
            input.function != functionFor(config.type)) {
            configureTouchInput(input, config.type);
            inputsChanged = true;
        }
    }
    if (inputsChanged) ModelManager_saveRadioControlSettings(inputs);
    if (layoutChanged) saveLayout();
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
