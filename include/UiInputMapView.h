#ifndef UI_INPUT_MAP_VIEW_H
#define UI_INPUT_MAP_VIEW_H

#include <lvgl.h>

static constexpr int UI_INPUT_MAP_ACTION_CHANNEL_BASE = 3000;
static constexpr int UI_INPUT_MAP_ACTION_OPTION_BASE = 3020;
static constexpr int UI_INPUT_MAP_ACTION_OPTION_STRIDE = 32;
static constexpr int UI_INPUT_MAP_ACTION_CALIBRATE = 3130;
static constexpr int UI_INPUT_MAP_ACTION_WIZARD = 3131;

inline int UiInputMapView_optionAction(int field, int option) {
    return UI_INPUT_MAP_ACTION_OPTION_BASE +
        field * UI_INPUT_MAP_ACTION_OPTION_STRIDE + option;
}

inline bool UiInputMapView_isOptionAction(int action) {
    return action >= UI_INPUT_MAP_ACTION_OPTION_BASE &&
        action < UI_INPUT_MAP_ACTION_OPTION_BASE +
            3 * UI_INPUT_MAP_ACTION_OPTION_STRIDE;
}

inline int UiInputMapView_actionField(int action) {
    return (action - UI_INPUT_MAP_ACTION_OPTION_BASE) /
        UI_INPUT_MAP_ACTION_OPTION_STRIDE;
}

inline int UiInputMapView_actionOption(int action) {
    return (action - UI_INPUT_MAP_ACTION_OPTION_BASE) %
        UI_INPUT_MAP_ACTION_OPTION_STRIDE;
}

typedef void (*UiInputMapView_ActivateFn)(int action);
typedef void (*UiInputMapView_FocusFn)(int action);

void UiInputMapView_begin(lv_obj_t *parent);
void UiInputMapView_setActivateCallback(UiInputMapView_ActivateFn callback);
void UiInputMapView_setFocusCallback(UiInputMapView_FocusFn callback);
void UiInputMapView_show(
    int channelIndex,
    int selectedField,
    bool channelFocused,
    const char *sourceOptions,
    int selectedSource,
    const char *functionOptions,
    int selectedFunction,
    const char *secondaryOptions,
    int selectedSecondary,
    bool sourceAssigned,
    bool showSecondary,
    bool canCalibrate,
    bool canRunWizard
);
void UiInputMapView_hide();
void UiInputMapView_release();

#endif
