#include "UiInputMapView.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "Config.h"
#include "DisplayConfig.h"
#include "UiChannelRail.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);

namespace {

constexpr int FIELD_COUNT = 3;
constexpr int LEFT_X = 8;
constexpr int LEFT_WIDTH = 136;
constexpr int RIGHT_X = 150;
int rightWidth() { return DisplayConfig_width() - RIGHT_X - 8; }
int viewHeight() { return DisplayConfig_height() - UI_CONTENT_Y; }

const char *const FIELD_NAMES[FIELD_COUNT] = {
    "SOURCE", "FUNCTION", "SECOND GPIO"
};

const char *const FIELD_HELP[FIELD_COUNT] = {
    "GPIO or touch control. Do not externally force GPIO45/46 at startup.",
    "Only functions compatible with that GPIO are shown.",
    "Second contact for a two-GPIO ON-OFF-ON switch."
};

lv_obj_t *container = nullptr;
UiChannelRail channelRail;
lv_obj_t *contextLabel = nullptr;
lv_obj_t *ruleLabel = nullptr;
lv_obj_t *fieldCards[FIELD_COUNT] = {nullptr};
lv_obj_t *fieldLabels[FIELD_COUNT] = {nullptr};
lv_obj_t *helpLabels[FIELD_COUNT] = {nullptr};
lv_obj_t *dropdowns[FIELD_COUNT] = {nullptr};
lv_obj_t *calibrateButton = nullptr;
lv_obj_t *calibrateLabel = nullptr;
lv_obj_t *wizardButton = nullptr;
lv_obj_t *wizardLabel = nullptr;

UiInputMapView_ActivateFn activateCallback = nullptr;
UiInputMapView_FocusFn focusCallback = nullptr;
int selectedChannel = 0;
int selectedFieldIndex = 0;
bool channelPaneFocused = true;
bool updatingDropdowns = false;
bool calibrationAvailable = false;
bool wizardAvailable = false;
int activeFieldCount = 2;

void closeDropdowns() {
    for (lv_obj_t *dropdown : dropdowns) {
        if (dropdown != nullptr &&
            lv_obj_is_valid(dropdown) &&
            lv_obj_has_class(dropdown, &lv_dropdown_class)) {
            lv_dropdown_close(dropdown);
        }
    }
}

void handleOutsidePress(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_PRESSED) closeDropdowns();
}

void handleChannelInteraction() {
    closeDropdowns();
}

bool releaseInside(lv_event_t *event, lv_obj_t *object) {
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr || object == nullptr) return false;
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(object, &area);
    return point.x >= area.x1 && point.x <= area.x2 &&
        point.y >= area.y1 && point.y <= area.y2;
}

void refreshSelection() {
    UiChannelRail_setSelection(channelRail, selectedChannel, channelPaneFocused);
    for (int field = 0; field < FIELD_COUNT; field++) {
        const bool selected = field < activeFieldCount &&
            !channelPaneFocused &&
            field == selectedFieldIndex;
        UiTheme::styleCard(fieldCards[field], selected);
        lv_obj_set_style_text_color(
            fieldLabels[field],
            selected ? UiTheme::accentSoft() : UiTheme::text(),
            0
        );
    }
    if (calibrateButton != nullptr) {
        UiTheme::styleButton(
            calibrateButton,
            !channelPaneFocused && selectedFieldIndex == activeFieldCount,
            false
        );
        if (calibrationAvailable) {
            lv_obj_remove_state(calibrateButton, LV_STATE_DISABLED);
        } else {
            lv_obj_add_state(calibrateButton, LV_STATE_DISABLED);
        }
    }
    if (wizardButton != nullptr) {
        UiTheme::styleButton(
            wizardButton,
            !channelPaneFocused &&
                selectedFieldIndex == activeFieldCount + 1,
            false
        );
        if (wizardAvailable) {
            lv_obj_remove_state(wizardButton, LV_STATE_DISABLED);
        } else {
            lv_obj_add_state(wizardButton, LV_STATE_DISABLED);
        }
    }
}

void styleDropdown(lv_obj_t *dropdown) {
    lv_dropdown_set_symbol(dropdown, LV_SYMBOL_DOWN);
    lv_obj_set_style_bg_color(dropdown, UiTheme::button(), 0);
    lv_obj_set_style_text_color(dropdown, UiTheme::text(), 0);
    lv_obj_set_style_text_font(dropdown, UiTheme::bodyFont(), 0);
    lv_obj_set_style_border_width(dropdown, 1, 0);
    lv_obj_set_style_border_color(dropdown, UiTheme::border(), 0);
    lv_obj_set_style_radius(dropdown, UiTheme::innerRadius(), 0);
    lv_obj_set_style_border_color(
        dropdown,
        UiTheme::accentSoft(),
        LV_STATE_FOCUSED
    );

    lv_obj_t *list = lv_dropdown_get_list(dropdown);
    lv_obj_clear_flag(list, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_style_bg_color(list, UiTheme::surface(), 0);
    lv_obj_set_style_text_color(list, UiTheme::text(), 0);
    lv_obj_set_style_text_font(list, UiTheme::bodyFont(), 0);
    lv_obj_set_style_border_width(list, 1, 0);
    lv_obj_set_style_border_color(list, UiTheme::border(), 0);
    lv_obj_set_style_radius(list, UiTheme::cardRadius(), 0);
    lv_obj_set_style_bg_color(
        list,
        UiTheme::accent(),
        (lv_style_selector_t)(
            (uint32_t)LV_PART_SELECTED | (uint32_t)LV_STATE_CHECKED
        )
    );
    lv_obj_set_style_text_color(
        list,
        lv_color_white(),
        (lv_style_selector_t)(
            (uint32_t)LV_PART_SELECTED | (uint32_t)LV_STATE_CHECKED
        )
    );
}

void handleChannelFocus(int action) {
    selectedChannel = action - UI_INPUT_MAP_ACTION_CHANNEL_BASE;
    channelPaneFocused = true;
    refreshSelection();
    if (focusCallback != nullptr) focusCallback(action);
}

void handleChannelActivate(int action) {
    if (activateCallback != nullptr) activateCallback(action);
}

void handleDropdownEvent(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    const int field = (int)(intptr_t)lv_event_get_user_data(event);
    if (field < 0 || field >= FIELD_COUNT) return;
    if (code == LV_EVENT_PRESSED) {
        if (!channelPaneFocused && selectedFieldIndex == field) return;
        selectedFieldIndex = field;
        channelPaneFocused = false;
        refreshSelection();
        if (focusCallback != nullptr) focusCallback(field);
        return;
    }
    if (
        code == LV_EVENT_VALUE_CHANGED &&
        !updatingDropdowns &&
        activateCallback != nullptr
    ) {
        activateCallback(UiInputMapView_optionAction(
            field,
            (int)lv_dropdown_get_selected(dropdowns[field])
        ));
    }
}

void handleCalibrateInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (!calibrationAvailable) return;
    if (code == LV_EVENT_PRESSED) {
        closeDropdowns();
        if (!channelPaneFocused &&
            selectedFieldIndex == activeFieldCount) return;
        selectedFieldIndex = activeFieldCount;
        channelPaneFocused = false;
        refreshSelection();
        if (focusCallback != nullptr) focusCallback(activeFieldCount);
    } else if (code == LV_EVENT_RELEASED &&
        releaseInside(event, calibrateButton) &&
        activateCallback != nullptr) {
        activateCallback(UI_INPUT_MAP_ACTION_CALIBRATE);
    }
}

void handleWizardInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (!wizardAvailable) return;
    if (code == LV_EVENT_PRESSED) {
        closeDropdowns();
        if (!channelPaneFocused &&
            selectedFieldIndex == activeFieldCount + 1) return;
        selectedFieldIndex = activeFieldCount + 1;
        channelPaneFocused = false;
        refreshSelection();
        if (focusCallback != nullptr) focusCallback(activeFieldCount + 1);
    } else if (code == LV_EVENT_RELEASED &&
        releaseInside(event, wizardButton) &&
        activateCallback != nullptr) {
        activateCallback(UI_INPUT_MAP_ACTION_WIZARD);
    }
}

void applyFieldLayout(bool showSecondary) {
    activeFieldCount = showSecondary ? 3 : 2;
    if (showSecondary) {
        constexpr int compactHeight = 59;
        constexpr int compactGap = 6;
        for (int field = 0; field < FIELD_COUNT; field++) {
            UiTheme::setVisible(fieldCards[field], true);
            lv_obj_set_pos(
                fieldCards[field],
                RIGHT_X,
                30 + field * (compactHeight + compactGap)
            );
            lv_obj_set_size(fieldCards[field], rightWidth(), compactHeight);
            lv_obj_set_pos(fieldLabels[field], 12, 8);
            UiTheme::setVisible(helpLabels[field], false);
            lv_obj_set_size(dropdowns[field],
                DisplayConfig_isPortrait() ? rightWidth() - 20 : 138, 38);
            lv_obj_align(dropdowns[field], LV_ALIGN_RIGHT_MID, -10, 0);
        }
        lv_label_set_text(
            ruleLabel,
            "TWO CONTACTS  >  ONE CHANNEL"
        );
    } else {
        if (dropdowns[2] != nullptr &&
            lv_obj_is_valid(dropdowns[2]) &&
            lv_obj_has_class(dropdowns[2], &lv_dropdown_class)) {
            lv_dropdown_close(dropdowns[2]);
        }
        for (int field = 0; field < 2; field++) {
            UiTheme::setVisible(fieldCards[field], true);
            lv_obj_set_pos(fieldCards[field], RIGHT_X, 30 + field * 97);
            lv_obj_set_size(fieldCards[field], rightWidth(), 91);
            lv_obj_set_pos(fieldLabels[field], 12, 9);
            UiTheme::setVisible(helpLabels[field],
                !DisplayConfig_isPortrait());
            lv_obj_set_size(dropdowns[field],
                DisplayConfig_isPortrait() ? rightWidth() - 20 : 138, 44);
            if (DisplayConfig_isPortrait()) {
                lv_obj_align(dropdowns[field], LV_ALIGN_BOTTOM_MID, 0, -7);
            }
            lv_obj_align(dropdowns[field], LV_ALIGN_RIGHT_MID, -10, 0);
        }
        UiTheme::setVisible(fieldCards[2], false);
        lv_label_set_text(ruleLabel, "CONTROL  >  RECEIVER CHANNEL");
    }
}

}  // namespace

void UiInputMapView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DisplayConfig_width(), viewHeight());
    lv_obj_add_flag(container, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        container, handleOutsidePress, LV_EVENT_PRESSED, nullptr);

    UiChannelRail_begin(
        channelRail,
        container,
        LEFT_X,
        7,
        29,
        LEFT_WIDTH,
        viewHeight() - 37,
        UI_INPUT_MAP_ACTION_CHANNEL_BASE,
        false,
        handleChannelActivate,
        handleChannelFocus,
        handleChannelInteraction
    );

    contextLabel = lv_label_create(container);
    lv_obj_set_style_text_font(contextLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(contextLabel, UiTheme::text(), 0);
    lv_obj_set_pos(contextLabel, RIGHT_X + 10, 5);

    ruleLabel = lv_label_create(container);
    lv_obj_set_style_text_font(ruleLabel, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(ruleLabel, UiTheme::muted(), 0);
    lv_obj_set_width(ruleLabel, rightWidth() - 70);
    lv_obj_set_style_text_align(ruleLabel, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_text(ruleLabel, "GLOBAL CONTROL  >  MODEL CHANNEL");
    lv_obj_set_pos(ruleLabel, RIGHT_X + 60, 7);

    constexpr int fieldsY = 30;
    constexpr int fieldGap = 6;
    constexpr int fieldHeight = 91;
    for (int field = 0; field < FIELD_COUNT; field++) {
        fieldCards[field] = UiTheme::createPanel(
            container,
            UiTheme::surface()
        );
        lv_obj_set_pos(
            fieldCards[field],
            RIGHT_X,
            fieldsY + field * (fieldHeight + fieldGap)
        );
        lv_obj_set_size(fieldCards[field], rightWidth(), fieldHeight);
        UiTheme::styleCard(fieldCards[field], false);

        fieldLabels[field] = lv_label_create(fieldCards[field]);
        lv_obj_set_style_text_font(
            fieldLabels[field],
            UiTheme::titleFont(),
            0
        );
        lv_obj_set_style_text_color(
            fieldLabels[field],
            UiTheme::text(),
            0
        );
        lv_label_set_text(fieldLabels[field], FIELD_NAMES[field]);
        lv_obj_set_pos(fieldLabels[field], 12, 9);

        helpLabels[field] = lv_label_create(fieldCards[field]);
        lv_obj_set_style_text_font(
            helpLabels[field],
            &lv_font_montserrat_10,
            0
        );
        lv_obj_set_style_text_color(
            helpLabels[field],
            UiTheme::muted(),
            0
        );
        lv_obj_set_width(helpLabels[field], 154);
        lv_label_set_long_mode(
            helpLabels[field],
            LV_LABEL_LONG_MODE_WRAP
        );
        lv_label_set_text(helpLabels[field], FIELD_HELP[field]);
        lv_obj_set_pos(helpLabels[field], 12, 38);

        dropdowns[field] = lv_dropdown_create(fieldCards[field]);
        lv_obj_set_size(dropdowns[field], 138, 44);
        lv_obj_align(dropdowns[field], LV_ALIGN_RIGHT_MID, -10, 0);
        lv_dropdown_set_dir(
            dropdowns[field],
            field == 0 ? LV_DIR_BOTTOM : LV_DIR_TOP
        );
        styleDropdown(dropdowns[field]);
        lv_obj_add_event_cb(
            dropdowns[field],
            handleDropdownEvent,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)field)
        );
    }


    constexpr int actionGap = 6;
    const int actionWidth = (rightWidth() - actionGap) / 2;
    calibrateButton = UiTheme::createPanel(container, UiTheme::button());
    lv_obj_set_pos(calibrateButton, RIGHT_X, 224);
    lv_obj_set_size(calibrateButton, actionWidth, 38);
    UiTheme::styleButton(calibrateButton, false, false);
    lv_obj_add_flag(calibrateButton, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        calibrateButton,
        handleCalibrateInput,
        LV_EVENT_ALL,
        nullptr
    );
    lv_obj_set_ext_click_area(calibrateButton, 4);
    calibrateLabel = lv_label_create(calibrateButton);
    lv_obj_set_style_text_font(calibrateLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(calibrateLabel, UiTheme::text(), 0);
    lv_label_set_text(calibrateLabel, "RECALIBRATE");
    lv_obj_center(calibrateLabel);

    wizardButton = UiTheme::createPanel(container, UiTheme::button());
    lv_obj_set_pos(wizardButton, RIGHT_X + actionWidth + actionGap, 224);
    lv_obj_set_size(wizardButton, actionWidth, 38);
    UiTheme::styleButton(wizardButton, false, false);
    lv_obj_add_flag(wizardButton, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        wizardButton,
        handleWizardInput,
        LV_EVENT_ALL,
        nullptr
    );
    lv_obj_set_ext_click_area(wizardButton, 4);
    wizardLabel = lv_label_create(wizardButton);
    lv_obj_set_style_text_font(wizardLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(wizardLabel, UiTheme::text(), 0);
    lv_label_set_text(wizardLabel, "AUTO SETUP");
    lv_obj_center(wizardLabel);

    UiInputMapView_hide();
}

void UiInputMapView_setActivateCallback(
    UiInputMapView_ActivateFn callback
) {
    activateCallback = callback;
}

void UiInputMapView_setFocusCallback(UiInputMapView_FocusFn callback) {
    focusCallback = callback;
}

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
) {
    if (container == nullptr) return;
    applyFieldLayout(showSecondary);
    lv_label_set_text(
        calibrateLabel,
        showSecondary ? "VERIFY GLOBAL" : "RECALIBRATE"
    );
    selectedChannel = constrain(channelIndex, 0, CRSF_CHANNEL_COUNT - 1);
    selectedFieldIndex = constrain(selectedField, 0, activeFieldCount + 1);
    channelPaneFocused = channelFocused;
    calibrationAvailable = canCalibrate;
    wizardAvailable = canRunWizard;
    if (lv_obj_has_flag(container, LV_OBJ_FLAG_HIDDEN)) {
        UiChannelRail_resetScroll(channelRail);
    }

    lv_label_set_text_fmt(contextLabel, "CH%02d", selectedChannel + 1);
    const char *options[FIELD_COUNT] = {
        sourceOptions, functionOptions, secondaryOptions
    };
    const int selections[FIELD_COUNT] = {
        selectedSource, selectedFunction, selectedSecondary
    };

    updatingDropdowns = true;
    for (int field = 0; field < FIELD_COUNT; field++) {
        const char *nextOptions =
            options[field] != nullptr && options[field][0] != '\0'
                ? options[field]
                : "--";
        const char *currentOptions = lv_dropdown_get_options(dropdowns[field]);
        if (currentOptions == nullptr ||
            strcmp(currentOptions, nextOptions) != 0) {
            lv_dropdown_set_options(dropdowns[field], nextOptions);
        }
        lv_dropdown_set_selected(
            dropdowns[field],
            selections[field] >= 0 ? (uint16_t)selections[field] : 0
        );
        const bool enabled = field == 0 ||
            (sourceAssigned && (field < 2 || showSecondary));
        if (enabled) lv_obj_remove_state(dropdowns[field], LV_STATE_DISABLED);
        else lv_obj_add_state(dropdowns[field], LV_STATE_DISABLED);
    }
    updatingDropdowns = false;

    refreshSelection();
    UiTheme::setVisible(container, true);
}

void UiInputMapView_hide() {
    if (container == nullptr) return;
    closeDropdowns();
    UiChannelRail_resetScroll(channelRail);
    UiTheme::setVisible(container, false);
}

void UiInputMapView_release() {
    lv_obj_t *releasedContainer = container;
    container = nullptr;
    UiChannelRail_release(channelRail);
    contextLabel = nullptr;
    ruleLabel = nullptr;
    for (int field = 0; field < FIELD_COUNT; field++) {
        fieldCards[field] = nullptr;
        fieldLabels[field] = nullptr;
        helpLabels[field] = nullptr;
        dropdowns[field] = nullptr;
    }
    calibrateButton = nullptr;
    calibrateLabel = nullptr;
    wizardButton = nullptr;
    wizardLabel = nullptr;
    updatingDropdowns = false;
    if (releasedContainer != nullptr && lv_obj_is_valid(releasedContainer)) {
        lv_obj_delete_async(releasedContainer);
    }
}
