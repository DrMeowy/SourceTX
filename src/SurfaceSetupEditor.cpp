#include "SurfaceSetupEditor.h"

#include "ModelManager.h"
#include "SharedState.h"
#include "SurfaceSetupView.h"
#include "UiGlobalActions.h"
#include "UiManager.h"

namespace {

SurfaceSetupEditor_NavigateFn navigateFn = nullptr;
SurfaceSetupEditor_RedrawFn redrawFn = nullptr;
uint8_t activeModelIndex = 1;
ModelConfig workingModel;
bool loaded = false;
bool dirty = false;
int selected = 0;
int lastAdvancedIndex = 6;
uint8_t editProfile = 0;

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

void loadModel() {
    uint8_t index = activeModelIndex;
    if (!SharedState_getActiveModel(workingModel, index)) {
        workingModel = ModelManager_createDefaultModel(activeModelIndex);
    }
    loaded = true;
    dirty = false;
}

void publish() {
    SharedState_setActiveModel(workingModel, activeModelIndex);
    dirty = true;
}

void commit() {
    if (loaded && dirty) {
        ModelManager_saveModelToStorage(activeModelIndex, workingModel);
    }
    dirty = false;
}

void wrapSelection(int count) {
    if (selected < 0) selected = count - 1;
    else if (selected >= count) selected = 0;
}

void adjustProfileValue(int row, int direction) {
    DriveProfileConfig &profile = workingModel.driveProfiles.profiles[editProfile];
    if (row == 0 || row == 2) {
        uint8_t &rate = row == 0
            ? profile.steeringRatePercent
            : profile.throttleRatePercent;
        int value = (int)rate + direction * 5;
        if (value > 100) value = 0;
        if (value < 0) value = 100;
        rate = (uint8_t)value;
    } else if (row == 1 || row == 3) {
        int8_t &expo = row == 1
            ? profile.steeringExpoPercent
            : profile.throttleExpoPercent;
        int value = (int)expo + direction * 5;
        if (value > 100) value = -100;
        if (value < -100) value = 100;
        expo = (int8_t)value;
    }
    publish();
    redraw();
}

void adjustFourWs(int row, int direction) {
    FourWheelSteerConfig &config = workingModel.fourWheelSteer;
    if (row == 0) config.enabled = !config.enabled;
    else if (row == 1) {
        int mode = (int)config.mode + direction;
        if (mode < FOUR_WS_COUNTER_PHASE) mode = FOUR_WS_REAR_ONLY;
        if (mode > FOUR_WS_REAR_ONLY) mode = FOUR_WS_COUNTER_PHASE;
        config.mode = (FourWheelSteerMode)mode;
    } else if (row == 2 || row == 3) {
        uint8_t &channel = row == 2 ? config.frontChannel : config.rearChannel;
        int next = (int)channel + direction;
        if (next < 0) next = CRSF_CHANNEL_COUNT - 1;
        if (next >= CRSF_CHANNEL_COUNT) next = 0;
        channel = (uint8_t)next;
    } else if (row == 4) {
        config.rearRatePercent = (uint8_t)constrain(
            (int)config.rearRatePercent + direction * 5, 0, 100);
    }
    publish();
    redraw();
}

void activate(UiScreen screen, int row) {
    if (screen == SCREEN_ADV_DRIVE_PROFILES) {
        if (row == 0) {
            workingModel.driveProfiles.activeProfile =
                (workingModel.driveProfiles.activeProfile + 1) %
                DRIVE_PROFILE_COUNT;
            publish();
            redraw();
        } else if (row <= DRIVE_PROFILE_COUNT) {
            editProfile = (uint8_t)(row - 1);
            selected = 0;
            navigate(SCREEN_ADV_DRIVE_PROFILE_EDIT);
        }
    } else if (screen == SCREEN_ADV_DRIVE_PROFILE_EDIT) {
        adjustProfileValue(row, 1);
    } else if (screen == SCREEN_ADV_4WS) {
        adjustFourWs(row, 1);
    }
}

}  // namespace

void SurfaceSetupEditor_begin(
    uint8_t modelIndex,
    SurfaceSetupEditor_NavigateFn navigateCallback,
    SurfaceSetupEditor_RedrawFn redrawCallback
) {
    activeModelIndex = modelIndex;
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

void SurfaceSetupEditor_setActiveModelIndex(uint8_t index) {
    activeModelIndex = index;
    loaded = false;
    dirty = false;
}

bool SurfaceSetupEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_ADV_DRIVE_PROFILES ||
        screen == SCREEN_ADV_DRIVE_PROFILE_EDIT ||
        screen == SCREEN_ADV_4WS;
}

bool SurfaceSetupEditor_openFromAdvancedList(int itemIndex) {
    if (itemIndex != 6 && itemIndex != 7) return false;
    lastAdvancedIndex = itemIndex;
    loadModel();
    selected = 0;
    navigate(itemIndex == 6 ? SCREEN_ADV_DRIVE_PROFILES : SCREEN_ADV_4WS);
    return true;
}

int SurfaceSetupEditor_lastAdvancedIndex() {
    return lastAdvancedIndex;
}

void SurfaceSetupEditor_render(UiScreen screen) {
    if (!loaded) loadModel();
    if (screen == SCREEN_ADV_DRIVE_PROFILES) {
        wrapSelection(DRIVE_PROFILE_COUNT + 1);
        SurfaceSetupView_showProfiles(workingModel, selected);
    } else if (screen == SCREEN_ADV_DRIVE_PROFILE_EDIT) {
        wrapSelection(4);
        SurfaceSetupView_showProfileEdit(workingModel, editProfile, selected);
    } else if (screen == SCREEN_ADV_4WS) {
        wrapSelection(5);
        SurfaceSetupView_showFourWheelSteer(workingModel, selected);
    }
}

void SurfaceSetupEditor_handleBack(UiScreen screen) {
    if (screen == SCREEN_ADV_DRIVE_PROFILE_EDIT) {
        selected = editProfile + 1;
        navigate(SCREEN_ADV_DRIVE_PROFILES);
        return;
    }
    commit();
    loaded = false;
    navigate(SCREEN_SETTINGS_ADVANCED);
}

void SurfaceSetupEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (left) {
        SurfaceSetupEditor_handleBack(screen);
        return;
    }
    if (up) selected--;
    else if (down) selected++;
    else if (screen == SCREEN_ADV_DRIVE_PROFILE_EDIT && right) {
        adjustProfileValue(selected, 1);
        return;
    } else if (screen == SCREEN_ADV_4WS && right) {
        adjustFourWs(selected, 1);
        return;
    } else if (mid) {
        activate(screen, selected);
        return;
    } else return;
    const int count = screen == SCREEN_ADV_DRIVE_PROFILES
        ? DRIVE_PROFILE_COUNT + 1
        : (screen == SCREEN_ADV_DRIVE_PROFILE_EDIT ? 4 : 5);
    wrapSelection(count);
    redraw();
}

void SurfaceSetupEditor_handleTouch(UiScreen screen, int itemOrAction) {
    if (itemOrAction == UI_GLOBAL_ACTION_SAVE) {
        SurfaceSetupEditor_handleBack(screen);
        return;
    }
    const int count = screen == SCREEN_ADV_DRIVE_PROFILES
        ? DRIVE_PROFILE_COUNT + 1
        : (screen == SCREEN_ADV_DRIVE_PROFILE_EDIT ? 4 : 5);
    if (itemOrAction < 0 || itemOrAction >= count) return;
    selected = itemOrAction;
    activate(screen, selected);
}

void SurfaceSetupEditor_handleFocus(UiScreen screen, int itemIndex) {
    const int count = screen == SCREEN_ADV_DRIVE_PROFILES
        ? DRIVE_PROFILE_COUNT + 1
        : (screen == SCREEN_ADV_DRIVE_PROFILE_EDIT ? 4 : 5);
    if (itemIndex >= 0 && itemIndex < count) selected = itemIndex;
}
