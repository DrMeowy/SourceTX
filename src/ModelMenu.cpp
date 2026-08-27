#include "ModelMenu.h"

#include <ctype.h>
#include <string.h>

#include "Config.h"
#include "ModelImageCatalog.h"
#include "ModelManager.h"
#include "ModelTemplates.h"
#include "SharedState.h"
#include "StartupPreflight.h"
#include "ReceiverMatchController.h"
#include "ReceiverProfileBindingStore.h"
#include "RuntimeSafety.h"
#include "UiGlobalActions.h"
#include "UiManager.h"
#include "UiModelRenameView.h"

enum ConfirmAction {
    CONFIRM_NONE = 0,
    CONFIRM_TEMPLATE
};

enum ModelOverlayAction {
    MODEL_OVERLAY_NONE = 0,
    MODEL_OVERLAY_NEW_PRESET,
    MODEL_OVERLAY_PASTE,
    MODEL_OVERLAY_DELETE,
    MODEL_OVERLAY_INFO
};

static constexpr uint32_t LIVE_MODEL_MUTEX_TIMEOUT_MS = 20;

static ModelCatalog modelCatalog;
static ModelConfig workingModel;
static uint8_t workingModelIndex = 0;
static bool workingModelValid = false;
static bool catalogStorageHealthy = true;
static uint8_t modelCount = 1;
static uint8_t activeIndex = 1;
static uint8_t focusedIndex = 1;
static int templateIndex = 0;
static bool newModelPresetFlow = false;

static bool clipboardValid = false;
static uint8_t clipboardSourceIndex = 0;
static char clipboardSourceName[sizeof(ModelConfig::name)] = {0};
static ConfirmAction confirmAction = CONFIRM_NONE;
static ModelOverlayAction overlayAction = MODEL_OVERLAY_NONE;
static char modelListStatus[40] = {0};

static char renameBuffer[sizeof(ModelConfig::vehicleDescription)];
static uint8_t renameCursor = 0;
static uint8_t renameMaximumLength = sizeof(ModelConfig::name) - 1;
static bool editingDescription = false;
static bool renameSelectAll = false;
static bool receiverAssignmentMode = false;
static bool receiverCreationFlow = false;
static bool newModelCreationPending = false;
static uint8_t receiverCreatedModelIndex = 0;
static ModelMenu_AssignmentFn receiverAssignmentFn = nullptr;
static ModelMenu_CreationFn receiverCreationFn = nullptr;

static ModelMenu_NavigateFn navigateFn = nullptr;
static ModelMenu_ActiveChangedFn activeChangedFn = nullptr;
static ModelMenu_RedrawFn redrawFn = nullptr;

static uint8_t clampIndex(uint8_t index) {
    if (index < 1) return 1;
    if (index > MODEL_COUNT_MAX) return MODEL_COUNT_MAX;
    return index;
}

static void invalidateWorkingModel() {
    workingModelIndex = 0;
    workingModelValid = false;
}

static void setFocusedIndex(uint8_t index) {
    const uint8_t clamped = clampIndex(index);
    if (focusedIndex != clamped) invalidateWorkingModel();
    focusedIndex = clamped;
}

static ModelCatalogEntry &focusedCatalogEntry() {
    return modelCatalog.entries[focusedIndex - 1];
}

static void updateCatalogFromModel(uint8_t index, const ModelConfig &model) {
    ModelCatalog_setModel(modelCatalog, index, model);
    if (modelCount < index) modelCount = index;
}

static bool loadWorkingModel(uint8_t index) {
    index = clampIndex(index);
    if (workingModelValid && workingModelIndex == index) return true;

    bool fallbackPersisted = false;
    const bool loaded = ModelManager_loadModelFromStorage(
        index,
        workingModel,
        &fallbackPersisted
    );
    if (!loaded && !fallbackPersisted) {
        invalidateWorkingModel();
        return false;
    }
    workingModelIndex = index;
    workingModelValid = true;
    updateCatalogFromModel(index, workingModel);
    return true;
}

static bool loadFocusedModel() {
    return loadWorkingModel(focusedIndex);
}

static ModelConfig &focusedModel() {
    return workingModel;
}

static bool reloadCatalog() {
    // Slot contents can shift after deletion or be replaced by another editor.
    // Never let the single full-model cache survive a catalog refresh.
    invalidateWorkingModel();
    catalogStorageHealthy = ModelManager_loadModelCatalog(modelCatalog);
    modelCount = modelCatalog.count;
    if (modelCount < 1) {
        ModelCatalog_clear(modelCatalog);
        ModelCatalog_setIdentity(
            modelCatalog,
            1,
            "MODEL 01",
            "NO DESCRIPTION",
            MODEL_IMAGE_BUGGY
        );
        modelCount = 1;
    }

    for (uint8_t index = 1; index <= modelCount; index++) {
        ReceiverModelBinding binding;
        ModelCatalogEntry &entry = modelCatalog.entries[index - 1];
        if (ReceiverProfileBindingStore_findModel(index, binding)) {
            entry.receiverSerial = binding.receiverSerial;
            entry.receiverHardwareId = binding.receiverHardwareId;
            entry.modelMatchId = binding.modelMatchId;
            entry.bindingIdentityType = binding.identityType;
            entry.bindingEnabled = binding.enabled;
        }
    }
    return catalogStorageHealthy;
}

static void navigate(UiScreen destination) {
    if (navigateFn != nullptr) navigateFn(destination);
}

static void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

static void displayName(uint8_t index, const char *stored, char *out, size_t outSize) {
    if (out == nullptr || outSize == 0) return;
    char defaultName[sizeof(ModelConfig::name)];
    snprintf(defaultName, sizeof(defaultName), "MODEL %02u", index);

    if (
        stored == nullptr ||
        stored[0] == '\0' ||
        strncmp(stored, defaultName, sizeof(defaultName)) == 0
    ) {
        snprintf(out, outSize, "UNNAMED");
    } else {
        snprintf(out, outSize, "%.15s", stored);
    }
}

static void clearClipboard() {
    clipboardValid = false;
    clipboardSourceIndex = 0;
    clipboardSourceName[0] = '\0';
}

static void dismissOverlay() {
    overlayAction = MODEL_OVERLAY_NONE;
    UiManager_hideConfirmation();
}

static void showInfoOverlay(const char *title, const char *message) {
    overlayAction = MODEL_OVERLAY_INFO;
    UiManager_showConfirmation(title, message, "OK", false, false);
}

static bool updateLiveModel(const ModelConfig &model, uint8_t index) {
    if (!SharedState_setActiveModel(
            model,
            index,
            pdMS_TO_TICKS(LIVE_MODEL_MUTEX_TIMEOUT_MS))) {
        showInfoOverlay(
            "MODEL NOT ACTIVATED",
            "LIVE MODEL STATE COULD NOT\nBE UPDATED"
        );
        return false;
    }
    activeIndex = index;
    UiManager_setModelLabel(
        index,
        model.name,
        model.vehicleDescription,
        model.imageId
    );
    if (activeChangedFn != nullptr) activeChangedFn(index);
    return true;
}

static bool persistModelWithRoutingGate(
    uint8_t index,
    const ModelConfig &model
) {
    if (index != activeIndex) {
        return ModelManager_saveModelToStorage(index, model);
    }
    // Route paste and template changes through the inhibited commit path.
    const bool committed = ModelManager_commitControlConfiguration(
        index,
        model,
        ModelManager_getRadioControlSettings()
    );
    if (!committed) return false;

    // The coherent commit already published the active payload. Keep every UI
    // consumer in sync as activation does, without publishing it a second time.
    UiManager_setModelLabel(
        index,
        model.name,
        model.vehicleDescription,
        model.imageId
    );
    if (activeChangedFn != nullptr) activeChangedFn(index);
    return true;
}

static void activateFocusedModel() {
    if (!loadFocusedModel()) {
        showInfoOverlay(
            "MODEL NOT LOADED",
            "MODEL STORAGE COULD NOT\nBE VERIFIED"
        );
        return;
    }
    const bool selectionChanged = focusedIndex != activeIndex;
    // Close the transport gate before replacing the live model. This avoids a single 4 ms frame from ever being
    // built with a newly selected profile before the preflight interlock is re-armed.
    ReceiverMatchController_prepareManualModelChange();
    if (selectionChanged) StartupPreflight_requireRecheck();
    if (!updateLiveModel(focusedModel(), focusedIndex)) return;
    if (selectionChanged) {
        if (!ModelManager_setActiveModelIndex(focusedIndex)) {
            showInfoOverlay(
                "MODEL INDEX NOT SAVED",
                "MODEL IS ACTIVE FOR THIS SESSION\nBUT RESTART MAY RESTORE THE OLD MODEL"
            );
            return;
        }
    }
    ReceiverMatchController_manualModelActivated(focusedIndex);
}

static void syncActiveFromSharedState() {
    uint8_t liveIndex = activeIndex;
    if (SharedState_getActiveModel(
            workingModel,
            liveIndex,
            pdMS_TO_TICKS(LIVE_MODEL_MUTEX_TIMEOUT_MS))) {
        activeIndex = clampIndex(liveIndex);
        workingModelIndex = activeIndex;
        workingModelValid = true;
        updateCatalogFromModel(activeIndex, workingModel);
    }
}

static void renderModelList() {
    static char labels[MODEL_COUNT_MAX][32];
    static const char *items[MODEL_COUNT_MAX];

    for (uint8_t index = 1; index <= modelCount; index++) {
        const ModelCatalogEntry &entry = modelCatalog.entries[index - 1];
        char name[sizeof(ModelConfig::name)];
        displayName(index, entry.name, name, sizeof(name));
        snprintf(
            labels[index - 1],
            sizeof(labels[index - 1]),
            "%02u: %.15s",
            index,
            name
        );
        items[index - 1] = labels[index - 1];
    }

    char footer[48];
    if (receiverAssignmentMode) {
        snprintf(footer, sizeof(footer), "SELECT MODEL FOR RECEIVER");
    } else if (!catalogStorageHealthy) {
        snprintf(footer, sizeof(footer), "MODEL DETAILS RECOVERY REQUIRED");
    } else if (modelListStatus[0] != '\0') {
        snprintf(footer, sizeof(footer), "%s", modelListStatus);
    } else if (clipboardValid) {
        snprintf(
            footer,
            sizeof(footer),
            "COPIED M%02u  |  SELECT DESTINATION",
            clipboardSourceIndex
        );
    } else footer[0] = '\0';

    UiManager_showModelGarage(
        items,
        modelCount,
        focusedIndex - 1,
        activeIndex - 1,
        focusedCatalogEntry().vehicleDescription,
        focusedCatalogEntry().imageId,
        footer,
        !receiverAssignmentMode && modelCount < MODEL_COUNT_MAX,
        !receiverAssignmentMode,
        !receiverAssignmentMode && clipboardValid,
        !receiverAssignmentMode && modelCount > 1
    );
}

static void renderTemplates() {
    if (!loadFocusedModel()) {
        showInfoOverlay(
            "MODEL NOT LOADED",
            "MODEL STORAGE COULD NOT\nBE VERIFIED"
        );
        return;
    }
    static const char *items[MODEL_TEMPLATE_COUNT];
    for (uint8_t index = 0; index < MODEL_TEMPLATE_COUNT; index++) {
        items[index] = ModelTemplates_name((ModelTemplateId)index);
    }

    char name[sizeof(ModelConfig::name)];
    displayName(focusedIndex, focusedModel().name, name, sizeof(name));
    UiManager_showModelTemplates(
        focusedIndex,
        name,
        focusedModel().vehicleDescription,
        focusedModel().imageId,
        focusedIndex == activeIndex,
        items,
        MODEL_TEMPLATE_COUNT,
        templateIndex
    );
}

static void beginTextEdit(bool description) {
    if (!loadFocusedModel()) {
        showInfoOverlay(
            "MODEL NOT LOADED",
            "MODEL STORAGE COULD NOT\nBE VERIFIED"
        );
        return;
    }
    memset(renameBuffer, 0, sizeof(renameBuffer));
    editingDescription = description;
    const ModelConfig &model = focusedModel();
    const char *source = description ? model.vehicleDescription : model.name;
    renameMaximumLength = description
        ? sizeof(model.vehicleDescription) - 1
        : sizeof(model.name) - 1;
    size_t sourceLength = strnlen(source, renameMaximumLength);
    if (sourceLength > renameMaximumLength) sourceLength = renameMaximumLength;

    static const char *allowed =
        " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_!@#$%^&*()=+[]{}\\|;:'\",.<>?/";
    for (size_t i = 0; i < sourceLength; i++) {
        char c = (char)toupper((unsigned char)source[i]);
        renameBuffer[i] = strchr(allowed, c) != nullptr ? c : ' ';
    }

    renameBuffer[sourceLength] = '\0';
    renameCursor = (uint8_t)sourceLength;
    renameSelectAll = sourceLength > 0;
    navigate(description ? SCREEN_MODEL_DESCRIPTION : SCREEN_MODEL_RENAME);
}

static void renderRename() {
    UiManager_showModelRename(
        focusedIndex,
        editingDescription ? "VEHICLE DESCRIPTION" : "NAME",
        renameBuffer,
        renameCursor,
        renameMaximumLength,
        renameSelectAll
    );
}

static void saveImageSelection(int imageIndex) {
    if (imageIndex < 0 || imageIndex >= MODEL_IMAGE_COUNT ||
        !ModelImageCatalog_isSelectable((ModelImageId)imageIndex)) return;
    if (!loadFocusedModel()) {
        showInfoOverlay(
            "IMAGE NOT SAVED",
            "MODEL STORAGE COULD NOT\nBE VERIFIED"
        );
        return;
    }
    const ModelImageId previousImage = focusedModel().imageId;
    focusedModel().imageId = (ModelImageId)imageIndex;
    if (!ModelManager_saveModelToStorage(focusedIndex, focusedModel())) {
        focusedModel().imageId = previousImage;
        showInfoOverlay("IMAGE NOT SAVED", "MODEL STORAGE COULD NOT\nBE UPDATED");
        return;
    }
    updateCatalogFromModel(focusedIndex, focusedModel());
    if (focusedIndex == activeIndex &&
        !updateLiveModel(focusedModel(), focusedIndex)) return;
    modelListStatus[0] = '\0';
    redraw();
}

static void cycleFocusedImage(int direction) {
    if (!loadFocusedModel()) return;
    saveImageSelection((int)ModelImageCatalog_cycle(
        focusedModel().imageId,
        direction
    ));
}

static void cycleRename(int direction) {
    static const char allowed[] =
        " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_!@#$%^&*()=+[]{}\\|;:'\",.<>?/";
    const size_t maximumLength = renameMaximumLength;
    size_t length = strnlen(renameBuffer, sizeof(renameBuffer));
    if (renameCursor > length) renameCursor = (uint8_t)length;
    if (renameCursor == length) {
        if (length >= maximumLength) return;
        renameBuffer[length] = ' ';
        renameBuffer[length + 1] = '\0';
    }
    const int count = (int)strlen(allowed);
    const char *found = strchr(allowed, renameBuffer[renameCursor]);
    int index = found == nullptr ? 0 : (int)(found - allowed);
    index += direction;
    if (index < 0) index = count - 1;
    if (index >= count) index = 0;
    renameBuffer[renameCursor] = allowed[index];
}

static void saveRename();

static bool appendNewModel() {
    uint8_t newIndex = 0;
    if (!ModelManager_appendDefaultModel(newIndex, workingModel)) {
        showInfoOverlay("MODEL LIMIT", "DELETE A MODEL BEFORE\nCREATING ANOTHER");
        return false;
    }
    modelCount = newIndex;
    updateCatalogFromModel(newIndex, workingModel);
    setFocusedIndex(newIndex);
    workingModelIndex = newIndex;
    workingModelValid = true;
    modelListStatus[0] = '\0';
    clearClipboard();
    return true;
}

static void beginNewModel(bool usePreset) {
    if (!appendNewModel()) {
        if (receiverCreationFlow) {
            receiverCreationFlow = false;
            ModelMenu_CreationFn callback = receiverCreationFn;
            receiverCreationFn = nullptr;
            if (callback != nullptr) callback(0, false);
        }
        return;
    }
    newModelCreationPending = true;
    receiverCreatedModelIndex = focusedIndex;
    newModelPresetFlow = usePreset;
    if (usePreset) {
        templateIndex = 0;
        navigate(SCREEN_MODEL_TEMPLATE);
    } else {
        beginTextEdit(false);
    }
}

static void requestNewModel() {
    overlayAction = MODEL_OVERLAY_NEW_PRESET;
    UiManager_showChoiceConfirmation(
        "NEW MODEL",
        "WOULD YOU LIKE TO USE\nA PRESET CONFIGURATION?",
        "YES",
        "NO",
        true,
        false,
        false
    );
}

static void copyFocusedModel() {
    clipboardValid = true;
    clipboardSourceIndex = focusedIndex;
    snprintf(
        clipboardSourceName,
        sizeof(clipboardSourceName),
        "%s",
        focusedCatalogEntry().name
    );
    snprintf(
        modelListStatus,
        sizeof(modelListStatus),
        "MODEL %02u COPIED",
        focusedIndex
    );
    redraw();
}

static void requestPasteToFocusedModel() {
    if (!clipboardValid) return;
    char message[96];
    snprintf(
        message,
        sizeof(message),
        "REPLACE MODEL %02u WITH\n%s AND ALL ITS SETTINGS?",
        focusedIndex,
        clipboardSourceName
    );
    overlayAction = MODEL_OVERLAY_PASTE;
    UiManager_showConfirmation("PASTE MODEL", message, "PASTE", true, false);
}

static void requestDeleteFocusedModel() {
    if (modelCount <= 1) {
        showInfoOverlay("MODEL REQUIRED", "THE ACTIVE COLLECTION MUST\nKEEP AT LEAST ONE MODEL");
        return;
    }
    char message[96];
    snprintf(
        message,
        sizeof(message),
        "DELETE MODEL %02u: %s?\nALL MODEL SETTINGS ARE REMOVED.",
        focusedIndex,
        focusedCatalogEntry().name
    );
    overlayAction = MODEL_OVERLAY_DELETE;
    UiManager_showConfirmation("DELETE MODEL", message, "DELETE", true, true);
}

static void insertRenameCharacter(char character) {
    const size_t maximumLength = renameMaximumLength;
    const size_t length = strnlen(renameBuffer, sizeof(renameBuffer));
    if (length >= maximumLength) return;
    if (renameCursor > length) renameCursor = (uint8_t)length;
    memmove(
        &renameBuffer[renameCursor + 1],
        &renameBuffer[renameCursor],
        length - renameCursor + 1
    );
    renameBuffer[renameCursor++] = character;
}

static void eraseRenameCharacter() {
    const size_t length = strnlen(renameBuffer, sizeof(renameBuffer));
    if (renameCursor == 0 || length == 0) return;
    memmove(
        &renameBuffer[renameCursor - 1],
        &renameBuffer[renameCursor],
        length - renameCursor + 1
    );
    renameCursor--;
}

static void handleRenameTouchAction(int action) {
    if (action == UI_GLOBAL_ACTION_SAVE) {
        saveRename();
        return;
    }
    if (action >= 32 && action <= 126) {
        if (renameSelectAll) {
            renameBuffer[0] = '\0';
            renameCursor = 0;
            renameSelectAll = false;
        }
        insertRenameCharacter((char)action);
    } else if (action == UI_MODEL_RENAME_BACKSPACE) {
        if (renameSelectAll) {
            renameBuffer[0] = '\0';
            renameCursor = 0;
            renameSelectAll = false;
        } else {
            eraseRenameCharacter();
        }
    } else if (action == UI_MODEL_RENAME_CLEAR) {
        renameBuffer[0] = '\0';
        renameCursor = 0;
    } else if (action == UI_MODEL_RENAME_CURSOR_LEFT) {
        if (renameSelectAll) {
            renameSelectAll = false;
            renameCursor = 0;
        } else if (renameCursor > 0) renameCursor--;
    } else if (action == UI_MODEL_RENAME_CURSOR_RIGHT) {
        const size_t length = strnlen(renameBuffer, sizeof(renameBuffer));
        if (renameSelectAll) {
            renameSelectAll = false;
            renameCursor = (uint8_t)length;
        } else if (renameCursor < length) renameCursor++;
    } else {
        return;
    }
    redraw();
}

static void saveRename() {
    char saved[sizeof(renameBuffer)];
    memcpy(saved, renameBuffer, sizeof(saved));
    saved[sizeof(saved) - 1] = '\0';

    size_t length = strnlen(saved, sizeof(saved));
    while (length > 0 && saved[length - 1] == ' ') {
        saved[--length] = '\0';
    }

    size_t first = 0;
    while (saved[first] == ' ') first++;
    if (first > 0 && saved[first] != '\0') {
        memmove(saved, &saved[first], strlen(&saved[first]) + 1);
    }
    if (saved[0] == '\0') {
        snprintf(
            saved,
            sizeof(saved),
            editingDescription ? "NO DESCRIPTION" : "MODEL %02u",
            focusedIndex
        );
    }

    if (!loadFocusedModel()) {
        showInfoOverlay(
            "MODEL NOT SAVED",
            "MODEL STORAGE COULD NOT\nBE VERIFIED"
        );
        return;
    }
    char previous[sizeof(ModelConfig::vehicleDescription)] = {0};
    if (editingDescription) {
        memcpy(
            previous,
            focusedModel().vehicleDescription,
            sizeof(focusedModel().vehicleDescription)
        );
        strncpy(
            focusedModel().vehicleDescription,
            saved,
            sizeof(focusedModel().vehicleDescription) - 1
        );
        focusedModel().vehicleDescription[
            sizeof(focusedModel().vehicleDescription) - 1
        ] = '\0';
    } else {
        memcpy(previous, focusedModel().name, sizeof(focusedModel().name));
        strncpy(
            focusedModel().name,
            saved,
            sizeof(focusedModel().name) - 1
        );
        focusedModel().name[sizeof(focusedModel().name) - 1] = '\0';
    }
    const bool savedToStorage =
        ModelManager_saveModelToStorage(focusedIndex, focusedModel());

    if (!savedToStorage) {
        if (editingDescription) {
            memcpy(
                focusedModel().vehicleDescription,
                previous,
                sizeof(focusedModel().vehicleDescription)
            );
        } else {
            memcpy(
                focusedModel().name,
                previous,
                sizeof(focusedModel().name)
            );
        }
        showInfoOverlay("MODEL NOT SAVED", "MODEL STORAGE COULD NOT\nBE UPDATED");
        return;
    }

    updateCatalogFromModel(focusedIndex, focusedModel());
    if (focusedIndex == activeIndex) {
        if (!updateLiveModel(focusedModel(), focusedIndex)) return;
    }

    const bool completedReceiverCreation = receiverCreationFlow &&
        newModelCreationPending && focusedIndex == receiverCreatedModelIndex;
    newModelCreationPending = false;
    if (completedReceiverCreation) {
        receiverCreationFlow = false;
        ModelMenu_CreationFn callback = receiverCreationFn;
        receiverCreationFn = nullptr;
        if (callback != nullptr) callback(focusedIndex, true);
        return;
    }
    navigate(SCREEN_MODEL_SELECT);
}

static void performOverlayAction() {
    const ModelOverlayAction action = overlayAction;
    dismissOverlay();

    if (action == MODEL_OVERLAY_NEW_PRESET) {
        beginNewModel(true);
        return;
    }

    if (action == MODEL_OVERLAY_PASTE) {
        if (!clipboardValid) return;
        const uint8_t destination = focusedIndex;
        if (!loadWorkingModel(clipboardSourceIndex) ||
            !persistModelWithRoutingGate(destination, workingModel)) {
            showInfoOverlay("PASTE FAILED", "MODEL STORAGE COULD NOT\nBE UPDATED");
            return;
        }
        updateCatalogFromModel(destination, workingModel);
        workingModelIndex = destination;
        workingModelValid = true;
        snprintf(
            modelListStatus,
            sizeof(modelListStatus),
            "MODEL %02u PASTED",
            destination
        );
        redraw();
        showInfoOverlay("MODEL PASTED", "NAME, DESCRIPTION AND ALL\nMODEL SETTINGS WERE COPIED");
        return;
    }

    if (action == MODEL_OVERLAY_DELETE) {
        const uint8_t deletedIndex = focusedIndex;
        uint8_t correctedActive = activeIndex;
        const bool inheritedConfigurationInhibit =
            RuntimeSafety_snapshot().configurationInhibit;
        RuntimeSafety_setConfigurationInhibit(true);
        if (!ModelManager_deleteModel(deletedIndex, correctedActive)) {
            StartupPreflight_requireRecheck();
            if (!inheritedConfigurationInhibit) {
                RuntimeSafety_setConfigurationInhibit(false);
            }
            showInfoOverlay("DELETE FAILED", "MODEL STORAGE COULD NOT\nBE UPDATED");
            return;
        }

        reloadCatalog();
        activeIndex = correctedActive;
        if (focusedIndex > modelCount) setFocusedIndex(modelCount);
        if (clipboardValid && clipboardSourceIndex == deletedIndex) {
            clearClipboard();
        } else if (clipboardValid && clipboardSourceIndex > deletedIndex) {
            clipboardSourceIndex--;
        }
        if (!loadWorkingModel(activeIndex) ||
            !updateLiveModel(workingModel, activeIndex)) {
            StartupPreflight_requireRecheck();
            RuntimeSafety_setFaultInhibit(true);
            if (!inheritedConfigurationInhibit) {
                RuntimeSafety_setConfigurationInhibit(false);
            }
            return;
        }
        StartupPreflight_requireRecheck();
        if (!inheritedConfigurationInhibit) {
            RuntimeSafety_setConfigurationInhibit(false);
        }
        ReceiverMatchController_modelCatalogChanged();
        snprintf(
            modelListStatus,
            sizeof(modelListStatus),
            "MODEL %02u DELETED",
            deletedIndex
        );
        redraw();
        showInfoOverlay("MODEL DELETED", "THE MODEL AND ITS SETTINGS\nWERE REMOVED");
    }
}

static void performOverlayCancelAction() {
    const ModelOverlayAction action = overlayAction;
    dismissOverlay();
    if (action == MODEL_OVERLAY_NEW_PRESET) beginNewModel(false);
}

static void renderConfirm() {
    if (!loadFocusedModel()) {
        showInfoOverlay(
            "MODEL NOT LOADED",
            "MODEL STORAGE COULD NOT\nBE VERIFIED"
        );
        return;
    }
    renderTemplates();
    char message[96];
    snprintf(
        message,
        sizeof(message),
        "USE %s?\nYOU CAN CHANGE ALL SETTINGS LATER.",
        ModelTemplates_name((ModelTemplateId)templateIndex)
    );
    UiManager_showConfirmation(
        "USE MODEL PRESET",
        message,
        "USE PRESET",
        true,
        false
    );
}

static void performConfirmedAction() {
    const bool candidateReady = loadFocusedModel() &&
        confirmAction == CONFIRM_TEMPLATE &&
        ModelTemplates_apply(workingModel, (ModelTemplateId)templateIndex);
    const bool saved = candidateReady &&
        persistModelWithRoutingGate(focusedIndex, workingModel);

    if (saved) {
        updateCatalogFromModel(focusedIndex, workingModel);
    } else {
        invalidateWorkingModel();
    }

    const bool renameNewModel = saved && newModelPresetFlow;
    newModelPresetFlow = false;
    confirmAction = CONFIRM_NONE;
    UiManager_hideConfirmation();
    if (renameNewModel) {
        beginTextEdit(false);
    } else {
        navigate(SCREEN_MODEL_SELECT);
        if (!saved) {
            showInfoOverlay(
                "PRESET NOT SAVED",
                "MODEL STORAGE COULD NOT\nBE UPDATED"
            );
        }
    }
}

void ModelMenu_begin(
    uint8_t activeModelIndex,
    ModelMenu_NavigateFn navigateCallback,
    ModelMenu_ActiveChangedFn activeChangedCallback,
    ModelMenu_RedrawFn redrawCallback
) {
    activeIndex = clampIndex(activeModelIndex);
    setFocusedIndex(activeIndex);
    navigateFn = navigateCallback;
    activeChangedFn = activeChangedCallback;
    redrawFn = redrawCallback;
    reloadCatalog();
    clearClipboard();
    overlayAction = MODEL_OVERLAY_NONE;
    confirmAction = CONFIRM_NONE;
    newModelPresetFlow = false;
    newModelCreationPending = false;
    receiverAssignmentMode = false;
    receiverCreationFlow = false;
    receiverCreatedModelIndex = 0;
    receiverAssignmentFn = nullptr;
    receiverCreationFn = nullptr;
    syncActiveFromSharedState();
}

void ModelMenu_open() {
    reloadCatalog();
    syncActiveFromSharedState();
    setFocusedIndex(activeIndex);
    newModelPresetFlow = false;
    modelListStatus[0] = '\0';
    clearClipboard();
    dismissOverlay();
    receiverAssignmentMode = false;
    receiverAssignmentFn = nullptr;
    receiverCreationFlow = false;
    receiverCreationFn = nullptr;
    newModelCreationPending = false;
    navigate(SCREEN_MODEL_SELECT);
}

void ModelMenu_startReceiverAssignment(ModelMenu_AssignmentFn callback) {
    ModelMenu_open();
    receiverAssignmentMode = true;
    receiverAssignmentFn = callback;
    snprintf(modelListStatus, sizeof(modelListStatus), "SELECT MODEL FOR RECEIVER");
    redraw();
}

void ModelMenu_startReceiverModelCreation(ModelMenu_CreationFn callback) {
    ModelMenu_open();
    receiverCreationFlow = true;
    receiverCreationFn = callback;
    requestNewModel();
}

void ModelMenu_returnFromSettings() {
    reloadCatalog();
    syncActiveFromSharedState();
    setFocusedIndex(activeIndex);
    newModelPresetFlow = false;
    clearClipboard();
    dismissOverlay();
    navigate(SCREEN_MODEL_SELECT);
}

bool ModelMenu_ownsScreen(UiScreen screen) {
    return screen == SCREEN_MODEL_SELECT ||
           screen == SCREEN_MODEL_RENAME ||
           screen == SCREEN_MODEL_DESCRIPTION ||
           screen == SCREEN_MODEL_TEMPLATE ||
           screen == SCREEN_MODEL_CONFIRM;
}

void ModelMenu_render(UiScreen screen) {
    switch (screen) {
        case SCREEN_MODEL_SELECT: renderModelList(); break;
        case SCREEN_MODEL_RENAME: renderRename(); break;
        case SCREEN_MODEL_DESCRIPTION: renderRename(); break;
        case SCREEN_MODEL_TEMPLATE: renderTemplates(); break;
        case SCREEN_MODEL_CONFIRM: renderConfirm(); break;
        default: break;
    }
}

void ModelMenu_handleBack(UiScreen screen) {
    if (overlayAction != MODEL_OVERLAY_NONE) {
        if (receiverCreationFlow &&
            overlayAction == MODEL_OVERLAY_NEW_PRESET) {
            dismissOverlay();
            receiverCreationFlow = false;
            newModelCreationPending = false;
            ModelMenu_CreationFn callback = receiverCreationFn;
            receiverCreationFn = nullptr;
            if (callback != nullptr) callback(0, false);
            navigate(SCREEN_DASHBOARD);
            return;
        }
        dismissOverlay();
        return;
    }
    if (screen == SCREEN_MODEL_SELECT) {
        if (receiverAssignmentMode) {
            receiverAssignmentMode = false;
            ModelMenu_AssignmentFn callback = receiverAssignmentFn;
            receiverAssignmentFn = nullptr;
            if (callback != nullptr) callback(0);
            return;
        }
        clearClipboard();
        navigate(SCREEN_DASHBOARD);
    } else if (screen == SCREEN_MODEL_TEMPLATE) {
        const bool renameNewModel = newModelPresetFlow;
        newModelPresetFlow = false;
        if (renameNewModel) beginTextEdit(false);
        else navigate(SCREEN_MODEL_SELECT);
    } else if (screen == SCREEN_MODEL_CONFIRM) {
        confirmAction = CONFIRM_NONE;
        UiManager_hideConfirmation();
        navigate(SCREEN_MODEL_TEMPLATE);
    } else if (screen == SCREEN_MODEL_RENAME || screen == SCREEN_MODEL_DESCRIPTION) {
        if (receiverCreationFlow && newModelCreationPending) {
            const uint8_t abandonedIndex = receiverCreatedModelIndex;
            uint8_t correctedActive = activeIndex;
            receiverCreationFlow = false;
            newModelCreationPending = false;
            receiverCreatedModelIndex = 0;
            ModelMenu_CreationFn callback = receiverCreationFn;
            receiverCreationFn = nullptr;
            if (modelCount > 1) {
                ModelManager_deleteModel(abandonedIndex, correctedActive);
                reloadCatalog();
                activeIndex = correctedActive;
                setFocusedIndex(activeIndex);
            }
            if (callback != nullptr) callback(0, false);
            navigate(SCREEN_DASHBOARD);
            return;
        }
        navigate(SCREEN_MODEL_SELECT);
    } else {
        confirmAction = CONFIRM_NONE;
        navigate(SCREEN_MODEL_SELECT);
    }
}

void ModelMenu_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (overlayAction != MODEL_OVERLAY_NONE) {
        if (left) {
            if (overlayAction == MODEL_OVERLAY_NEW_PRESET) {
                performOverlayCancelAction();
            } else {
                dismissOverlay();
            }
        } else if (mid) {
            if (overlayAction == MODEL_OVERLAY_INFO) dismissOverlay();
            else performOverlayAction();
        }
        return;
    }

    if (screen == SCREEN_MODEL_RENAME || screen == SCREEN_MODEL_DESCRIPTION) {
        if (left) {
            if (renameSelectAll) {
                renameSelectAll = false;
                renameCursor = 0;
            } else if (renameCursor == 0) {
                ModelMenu_handleBack(screen);
                return;
            } else {
                renameCursor--;
            }
        }
        const size_t length = strnlen(renameBuffer, sizeof(renameBuffer));
        if (right) {
            if (renameSelectAll) {
                renameSelectAll = false;
                renameCursor = (uint8_t)length;
            } else if (renameCursor < length) {
                renameCursor++;
            }
        }
        if (up || down) {
            if (renameSelectAll) {
                renameBuffer[0] = '\0';
                renameCursor = 0;
                renameSelectAll = false;
            }
            cycleRename(up ? 1 : -1);
        }
        if (mid) {
            saveRename();
            return;
        }
        redraw();
        return;
    }

    if (screen == SCREEN_MODEL_SELECT) {
        if (left) {
            ModelMenu_handleBack(screen);
            return;
        } else if (up) {
            setFocusedIndex(
                focusedIndex <= 1 ? modelCount : focusedIndex - 1
            );
        } else if (down) {
            setFocusedIndex(
                focusedIndex >= modelCount ? 1 : focusedIndex + 1
            );
        } else if (mid || right) {
            if (receiverAssignmentMode) {
                receiverAssignmentMode = false;
                ModelMenu_AssignmentFn callback = receiverAssignmentFn;
                receiverAssignmentFn = nullptr;
                if (callback != nullptr) callback(focusedIndex);
                return;
            }
            activateFocusedModel();
            modelListStatus[0] = '\0';
        }
        redraw();
        return;
    }

    if (left) {
        ModelMenu_handleBack(screen);
        return;
    }

    if (screen == SCREEN_MODEL_TEMPLATE) {
        if (up) {
            templateIndex = templateIndex <= 0
                ? MODEL_TEMPLATE_COUNT - 1
                : templateIndex - 1;
        }
        if (down) {
            templateIndex = templateIndex >= MODEL_TEMPLATE_COUNT - 1
                ? 0
                : templateIndex + 1;
        }
        if (mid || right) {
            confirmAction = CONFIRM_TEMPLATE;
            navigate(SCREEN_MODEL_CONFIRM);
            return;
        }
    } else if (screen == SCREEN_MODEL_CONFIRM) {
        if (mid || right) {
            performConfirmedAction();
            return;
        }
    }

    redraw();
}

void ModelMenu_handleTouch(UiScreen screen, int itemIndex) {
    if (overlayAction != MODEL_OVERLAY_NONE) {
        if (itemIndex == UI_GLOBAL_ACTION_DIALOG_CANCEL) {
            performOverlayCancelAction();
        } else if (itemIndex == UI_GLOBAL_ACTION_DIALOG_CONFIRM) {
            performOverlayAction();
        } else if (itemIndex == UI_GLOBAL_ACTION_DIALOG_OK) {
            dismissOverlay();
        }
        return;
    }

    if (screen == SCREEN_MODEL_SELECT) {
        if (receiverAssignmentMode && (
                itemIndex == UI_GLOBAL_ACTION_MODEL_NEW ||
                itemIndex == UI_GLOBAL_ACTION_MODEL_COPY ||
                itemIndex == UI_GLOBAL_ACTION_MODEL_PASTE ||
                itemIndex == UI_GLOBAL_ACTION_MODEL_DELETE ||
                itemIndex == UI_GLOBAL_ACTION_MODEL_IMAGE_PREVIOUS ||
                itemIndex == UI_GLOBAL_ACTION_MODEL_IMAGE_NEXT ||
                itemIndex == UI_GLOBAL_ACTION_MODEL_RENAME ||
                itemIndex == UI_GLOBAL_ACTION_MODEL_DESCRIPTION
            )) {
            return;
        }
        if (itemIndex == UI_GLOBAL_ACTION_MODEL_NEW) {
            requestNewModel();
            return;
        }
        if (itemIndex == UI_GLOBAL_ACTION_MODEL_COPY) {
            copyFocusedModel();
            return;
        }
        if (itemIndex == UI_GLOBAL_ACTION_MODEL_PASTE) {
            requestPasteToFocusedModel();
            return;
        }
        if (itemIndex == UI_GLOBAL_ACTION_MODEL_DELETE) {
            requestDeleteFocusedModel();
            return;
        }
        if (itemIndex == UI_GLOBAL_ACTION_MODEL_IMAGE_PREVIOUS) {
            cycleFocusedImage(-1);
            return;
        }
        if (itemIndex == UI_GLOBAL_ACTION_MODEL_IMAGE_NEXT) {
            cycleFocusedImage(1);
            return;
        }
        if (itemIndex == UI_GLOBAL_ACTION_MODEL_RENAME) {
            beginTextEdit(false);
            return;
        }
        if (itemIndex == UI_GLOBAL_ACTION_MODEL_DESCRIPTION) {
            beginTextEdit(true);
            return;
        }
    }

    if (screen == SCREEN_MODEL_RENAME || screen == SCREEN_MODEL_DESCRIPTION) {
        handleRenameTouchAction(itemIndex);
    } else if (screen == SCREEN_MODEL_SELECT && itemIndex >= 0 && itemIndex < modelCount) {
        setFocusedIndex(itemIndex + 1);
        if (receiverAssignmentMode) {
            receiverAssignmentMode = false;
            ModelMenu_AssignmentFn callback = receiverAssignmentFn;
            receiverAssignmentFn = nullptr;
            if (callback != nullptr) callback(focusedIndex);
            return;
        }
        activateFocusedModel();
        modelListStatus[0] = '\0';
        redraw();
    } else if (
        screen == SCREEN_MODEL_TEMPLATE &&
        itemIndex >= 0 &&
        itemIndex < MODEL_TEMPLATE_COUNT
    ) {
        templateIndex = itemIndex;
        confirmAction = CONFIRM_TEMPLATE;
        navigate(SCREEN_MODEL_CONFIRM);
    } else if (screen == SCREEN_MODEL_CONFIRM) {
        if (itemIndex == UI_GLOBAL_ACTION_DIALOG_CONFIRM) {
            performConfirmedAction();
        } else if (itemIndex == UI_GLOBAL_ACTION_DIALOG_CANCEL) {
            ModelMenu_handleBack(screen);
        }
    }
}

void ModelMenu_handleFocus(UiScreen screen, int itemIndex) {
    if (screen == SCREEN_MODEL_SELECT && itemIndex >= 0 && itemIndex < modelCount) {
        setFocusedIndex(itemIndex + 1);
    } else if (
        screen == SCREEN_MODEL_TEMPLATE &&
        itemIndex >= 0 && itemIndex < MODEL_TEMPLATE_COUNT
    ) {
        templateIndex = itemIndex;
    }
}
