#include "ModelMenu.h"

#include <ctype.h>
#include <string.h>

#include "Config.h"
#include "ModelManager.h"
#include "ModelTemplates.h"
#include "SharedState.h"
#include "UiGlobalActions.h"
#include "UiManager.h"
#include "UiModelRenameView.h"

enum ConfirmAction {
    CONFIRM_NONE = 0,
    CONFIRM_RESET,
    CONFIRM_TEMPLATE
};

enum ModelOverlayAction {
    MODEL_OVERLAY_NONE = 0,
    MODEL_OVERLAY_PASTE,
    MODEL_OVERLAY_DELETE,
    MODEL_OVERLAY_INFO
};

static ModelConfig models[MODEL_COUNT_MAX];
static uint8_t modelCount = 1;
static uint8_t activeIndex = 1;
static uint8_t focusedIndex = 1;
static int actionIndex = 0;
static int templateIndex = 0;
static int imageIndex = MODEL_IMAGE_BUGGY;

static ModelConfig clipboard;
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

static ModelMenu_NavigateFn navigateFn = nullptr;
static ModelMenu_ActiveChangedFn activeChangedFn = nullptr;
static ModelMenu_RedrawFn redrawFn = nullptr;

static uint8_t clampIndex(uint8_t index) {
    if (index < 1) return 1;
    if (index > MODEL_COUNT_MAX) return MODEL_COUNT_MAX;
    return index;
}

static ModelConfig &focusedModel() {
    return models[focusedIndex - 1];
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
    clipboard = ModelConfig();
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

static void updateLiveModel(const ModelConfig &model, uint8_t index) {
    SharedState_setActiveModel(model, index, pdMS_TO_TICKS(20));
    activeIndex = index;
    UiManager_setModelLabel(
        index,
        model.name,
        model.vehicleDescription,
        model.imageId
    );
    if (activeChangedFn != nullptr) activeChangedFn(index);
}

static void activateFocusedModel() {
    const bool selectionChanged = focusedIndex != activeIndex;
    updateLiveModel(focusedModel(), focusedIndex);
    if (selectionChanged) {
        ModelManager_setActiveModelIndex(focusedIndex);
    }
}

static void syncActiveFromSharedState() {
    ModelConfig live;
    uint8_t liveIndex = activeIndex;
    if (SharedState_getActiveModel(live, liveIndex, pdMS_TO_TICKS(20))) {
        activeIndex = clampIndex(liveIndex);
        models[activeIndex - 1] = live;
    }
}

static void renderModelList() {
    static char labels[MODEL_COUNT_MAX][32];
    static const char *items[MODEL_COUNT_MAX];

    for (uint8_t index = 1; index <= modelCount; index++) {
        char name[sizeof(ModelConfig::name)];
        displayName(index, models[index - 1].name, name, sizeof(name));
        snprintf(
            labels[index - 1],
            sizeof(labels[index - 1]),
            "%02u  %.15s",
            index,
            name
        );
        items[index - 1] = labels[index - 1];
    }

    char footer[48];
    if (modelListStatus[0] != '\0') {
        snprintf(footer, sizeof(footer), "%s", modelListStatus);
    } else if (clipboardValid) {
        snprintf(
            footer,
            sizeof(footer),
            "COPIED M%02u  |  SELECT DESTINATION",
            clipboardSourceIndex
        );
    } else {
        snprintf(footer, sizeof(footer), "TAP SELECT  |  TAP AGAIN FOR SETUP");
    }

    UiManager_showModelGarage(
        items,
        modelCount,
        focusedIndex - 1,
        activeIndex - 1,
        footer,
        modelCount < MODEL_COUNT_MAX,
        clipboardValid,
        modelCount > 1
    );
}

static void renderActions() {
    char name[sizeof(ModelConfig::name)];
    displayName(focusedIndex, focusedModel().name, name, sizeof(name));

    UiManager_showModelSetup(
        focusedIndex,
        name,
        focusedModel().vehicleDescription,
        focusedModel().imageId,
        focusedIndex == activeIndex,
        actionIndex
    );
}

static void renderTemplates() {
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
    memset(renameBuffer, 0, sizeof(renameBuffer));
    editingDescription = description;
    const ModelConfig &model = focusedModel();
    const char *source = description ? model.vehicleDescription : model.name;
    renameMaximumLength = description
        ? sizeof(model.vehicleDescription) - 1
        : sizeof(model.name) - 1;
    size_t sourceLength = strnlen(source, renameMaximumLength);
    if (sourceLength > renameMaximumLength) sourceLength = renameMaximumLength;

    static const char *allowed = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
    for (size_t i = 0; i < sourceLength; i++) {
        char c = (char)toupper((unsigned char)source[i]);
        renameBuffer[i] = strchr(allowed, c) != nullptr ? c : ' ';
    }

    renameBuffer[sourceLength] = '\0';
    renameCursor = (uint8_t)sourceLength;
    navigate(description ? SCREEN_MODEL_DESCRIPTION : SCREEN_MODEL_RENAME);
}

static void renderRename() {
    UiManager_showModelRename(
        focusedIndex,
        editingDescription ? "VEHICLE DESCRIPTION" : "NAME",
        renameBuffer,
        renameCursor,
        renameMaximumLength
    );
}

static void renderImagePicker() {
    UiManager_showModelImagePicker((ModelImageId)imageIndex);
}

static void saveImageSelection(int imageIndex) {
    if (imageIndex < 0 || imageIndex >= MODEL_IMAGE_COUNT) return;
    ModelConfig &model = focusedModel();
    model.imageId = (ModelImageId)imageIndex;
    ModelManager_saveModelToStorage(focusedIndex, model);
    if (focusedIndex == activeIndex) updateLiveModel(model, focusedIndex);
    actionIndex = 3;
    navigate(SCREEN_MODEL_ACTIONS);
}

static void cycleRename(int direction) {
    static const char allowed[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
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

static void beginNewModel() {
    uint8_t newIndex = 0;
    ModelConfig newModel;
    if (!ModelManager_appendDefaultModel(newIndex, newModel)) {
        showInfoOverlay("MODEL LIMIT", "DELETE A MODEL BEFORE\nCREATING ANOTHER");
        return;
    }
    modelCount = newIndex;
    models[newIndex - 1] = newModel;
    focusedIndex = newIndex;
    modelListStatus[0] = '\0';
    clearClipboard();
    beginTextEdit(false);
}

static void copyFocusedModel() {
    clipboard = focusedModel();
    clipboardValid = true;
    clipboardSourceIndex = focusedIndex;
    snprintf(
        clipboardSourceName,
        sizeof(clipboardSourceName),
        "%s",
        focusedModel().name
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
        focusedModel().name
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
    if (
        (action >= 'A' && action <= 'Z') ||
        (action >= '0' && action <= '9') ||
        action == ' ' || action == '-' || action == '_'
    ) {
        insertRenameCharacter((char)action);
    } else if (action == UI_MODEL_RENAME_BACKSPACE) {
        eraseRenameCharacter();
    } else if (action == UI_MODEL_RENAME_CLEAR) {
        renameBuffer[0] = '\0';
        renameCursor = 0;
    } else if (action == UI_MODEL_RENAME_CURSOR_LEFT) {
        if (renameCursor > 0) renameCursor--;
    } else if (action == UI_MODEL_RENAME_CURSOR_RIGHT) {
        const size_t length = strnlen(renameBuffer, sizeof(renameBuffer));
        if (renameCursor < length) renameCursor++;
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
            editingDescription ? "ACTIVE PROFILE" : "MODEL %02u",
            focusedIndex
        );
    }

    ModelConfig &model = focusedModel();
    if (editingDescription) {
        strncpy(
            model.vehicleDescription,
            saved,
            sizeof(model.vehicleDescription) - 1
        );
        model.vehicleDescription[sizeof(model.vehicleDescription) - 1] = '\0';
    } else {
        strncpy(model.name, saved, sizeof(model.name) - 1);
        model.name[sizeof(model.name) - 1] = '\0';
    }
    ModelManager_saveModelToStorage(focusedIndex, model);

    if (focusedIndex == activeIndex) {
        updateLiveModel(model, focusedIndex);
    }

    actionIndex = editingDescription ? 2 : 1;
    navigate(SCREEN_MODEL_ACTIONS);
}

static void performOverlayAction() {
    const ModelOverlayAction action = overlayAction;
    dismissOverlay();

    if (action == MODEL_OVERLAY_PASTE) {
        if (!clipboardValid) return;
        const uint8_t destination = focusedIndex;
        const ModelConfig candidate = clipboard;
        if (!ModelManager_saveModelToStorage(destination, candidate)) {
            showInfoOverlay("PASTE FAILED", "MODEL STORAGE COULD NOT\nBE UPDATED");
            return;
        }
        models[destination - 1] = candidate;
        if (destination == activeIndex) {
            updateLiveModel(models[destination - 1], destination);
        }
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
        if (!ModelManager_deleteModel(deletedIndex, correctedActive)) {
            showInfoOverlay("DELETE FAILED", "MODEL STORAGE COULD NOT\nBE UPDATED");
            return;
        }

        modelCount = ModelManager_getModelCount();
        ModelManager_loadAllModels(models);
        activeIndex = correctedActive;
        if (focusedIndex > modelCount) focusedIndex = modelCount;
        if (clipboardValid && clipboardSourceIndex > deletedIndex) {
            clipboardSourceIndex--;
        }
        updateLiveModel(models[activeIndex - 1], activeIndex);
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

static void renderConfirm() {
    if (confirmAction == CONFIRM_TEMPLATE) {
        renderTemplates();
        char message[96];
        snprintf(
            message,
            sizeof(message),
            "APPLY %s?\nTUNING IS RESET; CALIBRATION IS KEPT.",
            ModelTemplates_name((ModelTemplateId)templateIndex)
        );
        UiManager_showConfirmation(
            "APPLY MODEL TEMPLATE",
            message,
            "APPLY",
            true,
            false
        );
    } else {
        renderActions();
        UiManager_showConfirmation(
            "RESET MODEL",
            "ARE YOU SURE YOU WANT TO RESET?\n"
            "RESETTING WILL ERASE ALL MODEL SETTINGS.",
            "RESET",
            true,
            true
        );
    }
}

static void performConfirmedAction() {
    const ConfirmAction completedAction = confirmAction;
    ModelConfig candidate = focusedModel();
    bool candidateReady = false;

    if (confirmAction == CONFIRM_RESET) {
        candidate = ModelManager_createDefaultModel(focusedIndex);
        ModelManager_applyRadioControlSettings(candidate);
        candidateReady = true;
    } else if (confirmAction == CONFIRM_TEMPLATE) {
        candidateReady = ModelTemplates_apply(
            candidate,
            (ModelTemplateId)templateIndex
        );
    }

    if (
        candidateReady &&
        ModelManager_saveModelToStorage(focusedIndex, candidate)
    ) {
        focusedModel() = candidate;
        if (focusedIndex == activeIndex) {
            updateLiveModel(focusedModel(), focusedIndex);
        }
    }

    confirmAction = CONFIRM_NONE;
    UiManager_hideConfirmation();
    actionIndex = completedAction == CONFIRM_TEMPLATE ? 6 : 7;
    navigate(SCREEN_MODEL_ACTIONS);
}

static void enterAction() {
    switch (actionIndex) {
        case 0:
            activateFocusedModel();
            navigate(SCREEN_DASHBOARD);
            break;
        case 1:
            beginTextEdit(false);
            break;
        case 2:
            beginTextEdit(true);
            break;
        case 3:
            imageIndex = focusedModel().imageId;
            navigate(SCREEN_MODEL_IMAGE_SELECT);
            break;
        case 4:
            activateFocusedModel();
            navigate(SCREEN_SETTINGS_BASIC);
            break;
        case 5:
            activateFocusedModel();
            navigate(SCREEN_SETTINGS_ADVANCED);
            break;
        case 6:
            templateIndex = 0;
            navigate(SCREEN_MODEL_TEMPLATE);
            break;
        case 7:
            confirmAction = CONFIRM_RESET;
            navigate(SCREEN_MODEL_CONFIRM);
            break;
    }
}

void ModelMenu_begin(
    uint8_t activeModelIndex,
    ModelMenu_NavigateFn navigateCallback,
    ModelMenu_ActiveChangedFn activeChangedCallback,
    ModelMenu_RedrawFn redrawCallback
) {
    activeIndex = clampIndex(activeModelIndex);
    focusedIndex = activeIndex;
    navigateFn = navigateCallback;
    activeChangedFn = activeChangedCallback;
    redrawFn = redrawCallback;
    modelCount = ModelManager_getModelCount();
    clearClipboard();
    overlayAction = MODEL_OVERLAY_NONE;
    confirmAction = CONFIRM_NONE;
    actionIndex = 0;
    ModelManager_loadAllModels(models);
    syncActiveFromSharedState();
}

void ModelMenu_open() {
    modelCount = ModelManager_getModelCount();
    syncActiveFromSharedState();
    focusedIndex = activeIndex;
    actionIndex = 0;
    modelListStatus[0] = '\0';
    clearClipboard();
    dismissOverlay();
    navigate(SCREEN_MODEL_SELECT);
}

void ModelMenu_returnFromSettings() {
    syncActiveFromSharedState();
    focusedIndex = activeIndex;
    actionIndex = 0;
    clearClipboard();
    dismissOverlay();
    navigate(SCREEN_MODEL_ACTIONS);
}

bool ModelMenu_ownsScreen(UiScreen screen) {
    return screen == SCREEN_MODEL_SELECT ||
           screen == SCREEN_MODEL_ACTIONS ||
           screen == SCREEN_MODEL_RENAME ||
           screen == SCREEN_MODEL_DESCRIPTION ||
           screen == SCREEN_MODEL_IMAGE_SELECT ||
           screen == SCREEN_MODEL_TEMPLATE ||
           screen == SCREEN_MODEL_CONFIRM;
}

void ModelMenu_render(UiScreen screen) {
    switch (screen) {
        case SCREEN_MODEL_SELECT: renderModelList(); break;
        case SCREEN_MODEL_ACTIONS: renderActions(); break;
        case SCREEN_MODEL_RENAME: renderRename(); break;
        case SCREEN_MODEL_DESCRIPTION: renderRename(); break;
        case SCREEN_MODEL_IMAGE_SELECT: renderImagePicker(); break;
        case SCREEN_MODEL_TEMPLATE: renderTemplates(); break;
        case SCREEN_MODEL_CONFIRM: renderConfirm(); break;
        default: break;
    }
}

void ModelMenu_handleBack(UiScreen screen) {
    if (overlayAction != MODEL_OVERLAY_NONE) {
        dismissOverlay();
        return;
    }
    if (screen == SCREEN_MODEL_SELECT) {
        clearClipboard();
        navigate(SCREEN_DASHBOARD);
    } else if (screen == SCREEN_MODEL_ACTIONS) {
        navigate(SCREEN_MODEL_SELECT);
    } else if (screen == SCREEN_MODEL_TEMPLATE) {
        actionIndex = 6;
        navigate(SCREEN_MODEL_ACTIONS);
    } else if (screen == SCREEN_MODEL_IMAGE_SELECT) {
        actionIndex = 3;
        navigate(SCREEN_MODEL_ACTIONS);
    } else if (screen == SCREEN_MODEL_CONFIRM) {
        const ConfirmAction cancelledAction = confirmAction;
        confirmAction = CONFIRM_NONE;
        UiManager_hideConfirmation();
        if (cancelledAction == CONFIRM_TEMPLATE) {
            navigate(SCREEN_MODEL_TEMPLATE);
        } else {
            actionIndex = 7;
            navigate(SCREEN_MODEL_ACTIONS);
        }
    } else if (screen == SCREEN_MODEL_RENAME) {
        actionIndex = 1;
        navigate(SCREEN_MODEL_ACTIONS);
    } else if (screen == SCREEN_MODEL_DESCRIPTION) {
        actionIndex = 2;
        navigate(SCREEN_MODEL_ACTIONS);
    } else {
        confirmAction = CONFIRM_NONE;
        actionIndex = 0;
        navigate(SCREEN_MODEL_ACTIONS);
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
            dismissOverlay();
        } else if (mid) {
            if (overlayAction == MODEL_OVERLAY_INFO) dismissOverlay();
            else performOverlayAction();
        }
        return;
    }

    if (screen == SCREEN_MODEL_RENAME || screen == SCREEN_MODEL_DESCRIPTION) {
        if (left) {
            if (renameCursor == 0) {
                ModelMenu_handleBack(screen);
                return;
            }
            renameCursor--;
        }
        const size_t length = strnlen(renameBuffer, sizeof(renameBuffer));
        if (right && renameCursor < length) renameCursor++;
        if (up) cycleRename(1);
        if (down) cycleRename(-1);
        if (mid) {
            saveRename();
            return;
        }
        redraw();
        return;
    }

    if (screen == SCREEN_MODEL_IMAGE_SELECT) {
        int image = imageIndex;
        if (up || down) image = (image + 3) % MODEL_IMAGE_COUNT;
        else if (left) image = (image + MODEL_IMAGE_COUNT - 1) % MODEL_IMAGE_COUNT;
        else if (right) image = (image + 1) % MODEL_IMAGE_COUNT;
        if (mid) {
            saveImageSelection(image);
            return;
        }
        imageIndex = image;
        redraw();
        return;
    }

    if (screen == SCREEN_MODEL_SELECT) {
        if (left) {
            if ((focusedIndex % 2) == 0) focusedIndex--;
            else {
                ModelMenu_handleBack(screen);
                return;
            }
        } else if (right) {
            if ((focusedIndex % 2) == 1 && focusedIndex < modelCount) {
                focusedIndex++;
            }
        } else if (up) {
            if (focusedIndex > 2) focusedIndex -= 2;
            else {
                uint8_t candidate = modelCount;
                if ((candidate % 2) != (focusedIndex % 2) && candidate > 1) {
                    candidate--;
                }
                focusedIndex = candidate;
            }
        } else if (down) {
            if (focusedIndex + 2 <= modelCount) focusedIndex += 2;
            else focusedIndex = focusedIndex % 2 == 0 && modelCount >= 2 ? 2 : 1;
        } else if (mid) {
            actionIndex = 0;
            clearClipboard();
            navigate(SCREEN_MODEL_ACTIONS);
            return;
        }
        redraw();
        return;
    }

    if (left) {
        ModelMenu_handleBack(screen);
        return;
    }

    if (screen == SCREEN_MODEL_ACTIONS) {
        if (up) actionIndex = actionIndex <= 0 ? 7 : actionIndex - 1;
        if (down) actionIndex = actionIndex >= 7 ? 0 : actionIndex + 1;
        if (mid || right) {
            enterAction();
            return;
        }
    } else if (screen == SCREEN_MODEL_TEMPLATE) {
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
            dismissOverlay();
        } else if (itemIndex == UI_GLOBAL_ACTION_DIALOG_CONFIRM) {
            performOverlayAction();
        } else if (itemIndex == UI_GLOBAL_ACTION_DIALOG_OK) {
            dismissOverlay();
        }
        return;
    }

    if (screen == SCREEN_MODEL_SELECT) {
        if (itemIndex == UI_GLOBAL_ACTION_MODEL_NEW) {
            beginNewModel();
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
    }

    if (screen == SCREEN_MODEL_RENAME || screen == SCREEN_MODEL_DESCRIPTION) {
        handleRenameTouchAction(itemIndex);
    } else if (screen == SCREEN_MODEL_SELECT && itemIndex >= 0 && itemIndex < modelCount) {
        focusedIndex = itemIndex + 1;
        actionIndex = 0;
        clearClipboard();
        navigate(SCREEN_MODEL_ACTIONS);
    } else if (screen == SCREEN_MODEL_ACTIONS && itemIndex >= 0 && itemIndex < 8) {
        actionIndex = itemIndex;
        enterAction();
    } else if (
        screen == SCREEN_MODEL_IMAGE_SELECT &&
        itemIndex >= 0 && itemIndex < MODEL_IMAGE_COUNT
    ) {
        saveImageSelection(itemIndex);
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
        focusedIndex = itemIndex + 1;
    } else if (screen == SCREEN_MODEL_ACTIONS && itemIndex >= 0 && itemIndex < 8) {
        actionIndex = itemIndex;
    } else if (
        screen == SCREEN_MODEL_IMAGE_SELECT &&
        itemIndex >= 0 && itemIndex < MODEL_IMAGE_COUNT
    ) {
        imageIndex = itemIndex;
    } else if (
        screen == SCREEN_MODEL_TEMPLATE &&
        itemIndex >= 0 && itemIndex < MODEL_TEMPLATE_COUNT
    ) {
        templateIndex = itemIndex;
    }
}
