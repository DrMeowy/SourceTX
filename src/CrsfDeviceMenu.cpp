#include "CrsfDeviceMenu.h"

#include "CrsfDeviceManager.h"
#include "CrsfCommandMenu.h"
#include "CrsfDeviceMenuView.h"
#include "CrsfParameterPolicy.h"
#include "RuntimeSafety.h"
#include "StartupPreflight.h"
#include "UiManager.h"
#include "UiCrsfParameterDialogView.h"
#include "UiValueEditorView.h"

namespace {

CrsfDeviceMenu_NavigateFn navigateFn = nullptr;
CrsfDeviceMenu_RedrawFn redrawFn = nullptr;

int deviceSelection = 0;
int parameterSelection = 0;
int rootParameterSelection = 0;
uint8_t currentFolderId = 0;
uint8_t deviceSlots[CRSF_DEVICE_CACHE_MAX];
uint8_t deviceRowCount = 0;
uint8_t parameterIds[CRSF_PARAMETER_CACHE_MAX];
uint8_t parameterRowCount = 0;

uint8_t editParameterId = 0;
int32_t editValue = 0;
CrsfDeviceMenuEditState editState = CRSF_EDIT_IDLE;
bool inlineWritePending = false;
uint8_t inlineWriteParameterId = 0;
bool editWriteProtected = false;
bool inlineWriteProtected = false;
uint32_t lastRefreshMs = 0;

void releaseProtectedWrite(bool &protectedWrite, bool requirePreflight) {
    if (!protectedWrite) return;
    if (requirePreflight) StartupPreflight_requireRecheck();
    RuntimeSafety_setManagementInhibit(false);
    protectedWrite = false;
}

void navigate(UiScreen destination) {
    if (navigateFn != nullptr) navigateFn(destination);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

int wrapSelection(int value, int count) {
    if (count <= 0) return 0;
    if (value < 0) return count - 1;
    if (value >= count) return 0;
    return value;
}

void buildDeviceRows() {
    deviceRowCount = 0;
    for (uint8_t slot = 0; slot < CRSF_DEVICE_CACHE_MAX; slot++) {
        CrsfDeviceSnapshot device;
        if (CrsfDeviceManager_getDevice(slot, device)) {
            deviceSlots[deviceRowCount++] = slot;
        }
    }
    deviceSelection = deviceRowCount > 0
        ? wrapSelection(deviceSelection, deviceRowCount)
        : 0;
}

void buildParameterRows() {
    parameterRowCount = 0;
    for (uint8_t id = 1; id <= CRSF_PARAMETER_CACHE_MAX; id++) {
        CrsfParameterSnapshot parameter;
        if (
            CrsfDeviceManager_getParameter(id, parameter) &&
            !parameter.hidden &&
            parameter.parentId == currentFolderId &&
            CrsfParameterPolicy_isBrowsable(parameter.type)
        ) {
            parameterIds[parameterRowCount++] = id;
            if (currentFolderId != 0 &&
                parameterRowCount >= UI_CRSF_DIALOG_MAX_ROWS) break;
        }
    }
    parameterSelection = parameterRowCount > 0
        ? wrapSelection(parameterSelection, parameterRowCount)
        : 0;
}

void openSelectedDevice() {
    buildDeviceRows();
    if (deviceRowCount == 0) {
        CrsfDeviceManager_requestScan();
        redraw();
        return;
    }

    CrsfDeviceSnapshot device;
    if (!CrsfDeviceManager_getDevice(deviceSlots[deviceSelection], device)) return;
    if (!CrsfDeviceManager_requestParameterLoad(device.address)) return;
    parameterSelection = 0;
    rootParameterSelection = 0;
    currentFolderId = 0;
    navigate(SCREEN_CRSF_PARAMETERS);
}

void openParameter(uint8_t id) {
    CrsfParameterSnapshot parameter;
    if (!CrsfDeviceManager_getParameter(id, parameter)) return;
    if (!CrsfParameterPolicy_isBrowsable(parameter.type)) return;
    if (parameter.type == CRSF_PARAMETER_FOLDER) {
        if (currentFolderId == 0) {
            rootParameterSelection = parameterSelection;
        }
        currentFolderId = id;
        parameterSelection = 0;
        redraw();
        return;
    }
    if (parameter.type == CRSF_PARAMETER_COMMAND) {
        CrsfCommandMenu_open(id);
        return;
    }
    editParameterId = id;
    editValue = parameter.value;
    editState = CRSF_EDIT_IDLE;
    navigate(SCREEN_CRSF_PARAMETER_EDIT);
}

void openSelectedParameter() {
    buildParameterRows();
    if (parameterRowCount == 0) return;
    openParameter(parameterIds[parameterSelection]);
}

void closeFolder() {
    if (currentFolderId == 0) return;
    CrsfParameterSnapshot folder;
    const uint8_t parent =
        CrsfDeviceManager_getParameter(currentFolderId, folder)
            ? folder.parentId
            : 0;
    currentFolderId = parent;
    parameterSelection = parent == 0 ? rootParameterSelection : 0;
    redraw();
}

void adjustEdit(int direction) {
    CrsfParameterSnapshot parameter;
    if (
        editState == CRSF_EDIT_VERIFYING ||
        !CrsfDeviceManager_getParameter(editParameterId, parameter) ||
        !CrsfParameterPolicy_isEditable(parameter.type)
    ) {
        return;
    }

    const int32_t step = parameter.step > 0 ? parameter.step : 1;
    int64_t next = (int64_t)editValue + (int64_t)direction * step;
    if (next < parameter.minimum) next = parameter.maximum;
    if (next > parameter.maximum) next = parameter.minimum;
    editValue = (int32_t)next;
    editState = CRSF_EDIT_IDLE;
    redraw();
}

void applyEdit() {
    CrsfParameterSnapshot parameter;
    if (!CrsfDeviceManager_getParameter(editParameterId, parameter)) return;
    if (!CrsfParameterPolicy_isEditable(parameter.type)) {
        navigate(SCREEN_CRSF_PARAMETERS);
        return;
    }
    if (editState == CRSF_EDIT_VERIFYING) return;

    editWriteProtected =
        CrsfParameterPolicy_requiresTransportInhibit(
            parameter.type,
            parameter.name
        );
    if (editWriteProtected) RuntimeSafety_setManagementInhibit(true);
    const bool queued = CrsfDeviceManager_requestWriteInt(
        editParameterId,
        editValue
    );
    editState = queued ? CRSF_EDIT_VERIFYING : CRSF_EDIT_REJECTED;
    if (!queued && editWriteProtected) {
        releaseProtectedWrite(editWriteProtected, false);
    }
    redraw();
}

bool applyInlineSelection(int action) {
    if (action < UI_CRSF_PARAMETER_DROPDOWN_BASE) return false;
    const int encoded = action - UI_CRSF_PARAMETER_DROPDOWN_BASE;
    const int parameterId =
        encoded / UI_CRSF_PARAMETER_DROPDOWN_STRIDE;
    const int option = encoded % UI_CRSF_PARAMETER_DROPDOWN_STRIDE;
    if (parameterId <= 0 || parameterId > CRSF_PARAMETER_CACHE_MAX) {
        return true;
    }

    CrsfParameterSnapshot parameter;
    if (!CrsfDeviceManager_getParameter((uint8_t)parameterId, parameter) ||
        !CrsfParameterPolicy_isEditable(parameter.type)) return true;

    int32_t value = option;
    if (parameter.type != CRSF_PARAMETER_TEXT_SELECTION) {
        const int32_t step = parameter.step > 0 ? parameter.step : 1;
        const int64_t candidate =
            (int64_t)parameter.minimum + (int64_t)option * step;
        if (candidate < parameter.minimum || candidate > parameter.maximum) {
            redraw();
            return true;
        }
        value = (int32_t)candidate;
    }

    inlineWriteProtected =
        CrsfParameterPolicy_requiresTransportInhibit(
            parameter.type,
            parameter.name
        );
    if (inlineWriteProtected) RuntimeSafety_setManagementInhibit(true);
    if (CrsfDeviceManager_requestWriteInt((uint8_t)parameterId, value)) {
        inlineWritePending = true;
        inlineWriteParameterId = (uint8_t)parameterId;
    } else {
        if (inlineWriteProtected) RuntimeSafety_setManagementInhibit(false);
        inlineWriteProtected = false;
        // Restore the module-confirmed value if the management bus was busy.
        redraw();
    }
    return true;
}

}  // namespace

void CrsfDeviceMenu_begin(
    CrsfDeviceMenu_NavigateFn navigateCallback,
    CrsfDeviceMenu_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
    CrsfCommandMenu_begin(navigateCallback, redrawCallback);
}

void CrsfDeviceMenu_open() {
    deviceSelection = 0;
    parameterSelection = 0;
    rootParameterSelection = 0;
    currentFolderId = 0;
    editState = CRSF_EDIT_IDLE;
    inlineWritePending = false;
    inlineWriteParameterId = 0;
    editWriteProtected = false;
    inlineWriteProtected = false;
    RuntimeSafety_setManagementInhibit(false);
    CrsfDeviceManager_requestScan();
    navigate(SCREEN_CRSF_DEVICES);
}

bool CrsfDeviceMenu_ownsScreen(UiScreen screen) {
    return
        screen == SCREEN_CRSF_DEVICES ||
        screen == SCREEN_CRSF_PARAMETERS ||
        screen == SCREEN_CRSF_PARAMETER_EDIT ||
        screen == SCREEN_CRSF_COMMAND;
}

void CrsfDeviceMenu_render(UiScreen screen) {
    if (screen == SCREEN_CRSF_DEVICES) {
        CrsfDeviceMenuView_showDevices(deviceSelection);
    } else if (screen == SCREEN_CRSF_PARAMETERS) {
        CrsfDeviceMenuView_showParameters(
            currentFolderId == 0
                ? parameterSelection
                : rootParameterSelection,
            0
        );
        if (currentFolderId != 0) {
            CrsfDeviceMenuView_showFolder(
                parameterSelection, currentFolderId);
        }
    } else if (screen == SCREEN_CRSF_PARAMETER_EDIT) {
        CrsfDeviceMenuView_showParameters(rootParameterSelection, 0);
        CrsfDeviceMenuView_showEdit(editParameterId, editValue, editState);
    } else if (screen == SCREEN_CRSF_COMMAND) {
        CrsfCommandMenu_render();
    }
}

void CrsfDeviceMenu_handleBack(UiScreen screen) {
    if ((screen == SCREEN_CRSF_PARAMETER_EDIT &&
         editState == CRSF_EDIT_VERIFYING && editWriteProtected) ||
        (screen == SCREEN_CRSF_PARAMETERS &&
         inlineWritePending && inlineWriteProtected)) {
        UiManager_showRuntimeToast("ELRS UPDATE", "WAIT FOR MODULE RESPONSE");
        return;
    }
    if (screen == SCREEN_CRSF_COMMAND) {
        CrsfCommandMenu_handleBack();
    } else if (screen == SCREEN_CRSF_PARAMETER_EDIT) {
        navigate(SCREEN_CRSF_PARAMETERS);
    } else if (screen == SCREEN_CRSF_PARAMETERS) {
        if (currentFolderId != 0) {
            closeFolder();
        } else {
            navigate(SCREEN_CRSF_DEVICES);
        }
    } else {
        navigate(SCREEN_SETTINGS_RECEIVER);
    }
}

void CrsfDeviceMenu_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (screen == SCREEN_CRSF_COMMAND) {
        CrsfCommandMenu_handleInput(left);
        return;
    }

    if (left) {
        CrsfDeviceMenu_handleBack(screen);
        return;
    }

    if (screen == SCREEN_CRSF_DEVICES) {
        buildDeviceRows();
        if (right) {
            CrsfDeviceManager_requestScan();
            deviceSelection = 0;
            redraw();
        } else if (deviceRowCount > 0 && (up || down)) {
            deviceSelection = wrapSelection(
                deviceSelection + (up ? -1 : 1),
                deviceRowCount
            );
            redraw();
        } else if (mid) {
            openSelectedDevice();
        }
        return;
    }

    if (screen == SCREEN_CRSF_PARAMETERS) {
        buildParameterRows();
        if (parameterRowCount > 0 && (up || down)) {
            parameterSelection = wrapSelection(
                parameterSelection + (up ? -1 : 1),
                parameterRowCount
            );
            if (currentFolderId == 0) {
                rootParameterSelection = parameterSelection;
            }
            redraw();
        } else if (mid || right) {
            openSelectedParameter();
        }
        return;
    }

    if (screen == SCREEN_CRSF_PARAMETER_EDIT) {
        if (up || right) adjustEdit(1);
        else if (down) adjustEdit(-1);
        else if (mid) applyEdit();
    }
}

void CrsfDeviceMenu_handleTouch(UiScreen screen, int itemOrAction) {
    if (screen == SCREEN_CRSF_COMMAND) return;
    if (screen == SCREEN_CRSF_DEVICES) {
        buildDeviceRows();
        if (deviceRowCount == 0) {
            CrsfDeviceManager_requestScan();
            redraw();
        } else if (itemOrAction >= 0 && itemOrAction < deviceRowCount) {
            deviceSelection = itemOrAction;
            openSelectedDevice();
        }
        return;
    }

    if (screen == SCREEN_CRSF_PARAMETERS) {
        if (itemOrAction == UI_CRSF_DIALOG_ACTION_CLOSE) {
            closeFolder();
            return;
        }
        if (itemOrAction >= UI_CRSF_DIALOG_ACTION_PARAMETER_BASE &&
            itemOrAction < UI_CRSF_DIALOG_ACTION_PARAMETER_BASE + 256) {
            openParameter((uint8_t)(
                itemOrAction - UI_CRSF_DIALOG_ACTION_PARAMETER_BASE));
            return;
        }
        if (applyInlineSelection(itemOrAction)) return;
        buildParameterRows();
        if (itemOrAction >= 0 && itemOrAction < parameterRowCount) {
            parameterSelection = itemOrAction;
            if (currentFolderId == 0) {
                rootParameterSelection = parameterSelection;
            }
            if (CrsfDeviceMenuView_openInlineDropdown(itemOrAction)) return;
            openSelectedParameter();
        }
        return;
    }

    if (screen != SCREEN_CRSF_PARAMETER_EDIT) return;
    if (itemOrAction == UI_CRSF_DIALOG_ACTION_CLOSE) {
        navigate(SCREEN_CRSF_PARAMETERS);
    } else if (itemOrAction == UI_VALUE_ACTION_DECREMENT) adjustEdit(-1);
    else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) adjustEdit(1);
    else if (itemOrAction == UI_VALUE_ACTION_SAVE) applyEdit();
}

void CrsfDeviceMenu_handleFocus(UiScreen screen, int itemIndex) {
    if (screen == SCREEN_CRSF_DEVICES) {
        buildDeviceRows();
        if (itemIndex >= 0 && itemIndex < deviceRowCount) deviceSelection = itemIndex;
    } else if (screen == SCREEN_CRSF_PARAMETERS) {
        buildParameterRows();
        if (itemIndex >= 0 && itemIndex < parameterRowCount) {
            parameterSelection = itemIndex;
            if (currentFolderId == 0) {
                rootParameterSelection = parameterSelection;
            }
        }
    }
}

void CrsfDeviceMenu_update(UiScreen screen) {
    if (!CrsfDeviceMenu_ownsScreen(screen)) return;
    if (screen == SCREEN_CRSF_COMMAND) {
        CrsfCommandMenu_update();
        return;
    }
    const uint32_t now = millis();
    if (now - lastRefreshMs < 150) return;
    lastRefreshMs = now;

    static CrsfDeviceManagerStatus lastStatus;
    bool shouldRedraw = false;
    CrsfDeviceManagerStatus currentStatus;

    if (CrsfDeviceManager_getStatus(currentStatus)) {
        if (
            currentStatus.scanning != lastStatus.scanning ||
            currentStatus.loadingParameters != lastStatus.loadingParameters ||
            currentStatus.deviceCount != lastStatus.deviceCount ||
            currentStatus.parametersLoaded != lastStatus.parametersLoaded
        ) {
            shouldRedraw = true;
            lastStatus = currentStatus;
        }
    }

    if (screen == SCREEN_CRSF_PARAMETER_EDIT && editState == CRSF_EDIT_VERIFYING) {
        CrsfParameterSnapshot parameter;
        if (
            CrsfDeviceManager_getParameter(editParameterId, parameter) &&
            !parameter.writePending
        ) {
            editState = parameter.value == editValue
                ? CRSF_EDIT_VERIFIED
                : CRSF_EDIT_REJECTED;
            if (editWriteProtected) {
                releaseProtectedWrite(editWriteProtected, true);
            }
            shouldRedraw = true;
        }
    }

    if (screen == SCREEN_CRSF_PARAMETERS && inlineWritePending) {
        CrsfParameterSnapshot parameter;
        if (CrsfDeviceManager_getParameter(
                inlineWriteParameterId, parameter) &&
            !parameter.writePending) {
            inlineWritePending = false;
            inlineWriteParameterId = 0;
            if (inlineWriteProtected) {
                releaseProtectedWrite(inlineWriteProtected, true);
            }
            shouldRedraw = true;
        }
    }

    if (shouldRedraw) redraw();
}
