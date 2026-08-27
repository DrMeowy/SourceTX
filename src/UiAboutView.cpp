#include "UiAboutView.h"

#include "SourceTxLogoFont.h"

#include <stdint.h>

#include "DisplayConfig.h"
#include "FirmwareInfo.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_14);
LV_FONT_DECLARE(lv_font_montserrat_20);

namespace {

lv_obj_t *container = nullptr;
constexpr int ACTION_COUNT = 2;
const char *const ACTION_LABELS[ACTION_COUNT] = {
    "UPDATE",
    "FACTORY RESET"
};

lv_obj_t *buttons[ACTION_COUNT] = {nullptr};
lv_obj_t *buttonLabels[ACTION_COUNT] = {nullptr};
UiAboutView_ActivateFn activateCallback = nullptr;
UiAboutView_FocusFn focusCallback = nullptr;
int selectedAction = 0;
int pressedAction = -1;

void refreshSelection() {
    for (int action = 0; action < ACTION_COUNT; action++) {
        const bool selected = action == selectedAction;
        UiTheme::styleButton(buttons[action], selected, false);
        lv_obj_set_style_border_width(buttons[action], selected ? 2 : 1, 0);
        lv_obj_set_style_border_color(
            buttons[action],
            action == 1
                ? UiTheme::danger()
                : (selected ? UiTheme::accent() : UiTheme::border()),
            0
        );
        lv_obj_set_style_text_color(
            buttonLabels[action],
            selected ? UiTheme::text() : UiTheme::muted(),
            0
        );
    }
}

bool releaseInside(lv_event_t *event, int action) {
    lv_indev_t *indev = lv_event_get_indev(event);
    if (
        indev == nullptr || action < 0 || action >= ACTION_COUNT ||
        buttons[action] == nullptr
    ) return false;
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(buttons[action], &area);
    return point.x >= area.x1 && point.x <= area.x2 &&
        point.y >= area.y1 && point.y <= area.y2;
}

void handleButtonInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    const int action = (int)(intptr_t)lv_event_get_user_data(event);
    if (code == LV_EVENT_PRESSED) {
        pressedAction = action;
        selectedAction = action;
        refreshSelection();
        if (focusCallback != nullptr) focusCallback(action);
    } else if (code == LV_EVENT_PRESS_LOST) {
        pressedAction = -1;
        refreshSelection();
    } else if (code == LV_EVENT_RELEASED) {
        const bool activate = pressedAction == action &&
            releaseInside(event, action);
        pressedAction = -1;
        if (activate && activateCallback != nullptr) activateCallback(action);
    }
}

void handleLogoInput(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_RELEASED &&
        activateCallback != nullptr) {
        activateCallback(UI_ABOUT_ACTION_DEVELOPER_TAP);
    }
}

}  // namespace

void UiAboutView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(
        container,
        DisplayConfig_width(),
        DisplayConfig_height() - UI_CONTENT_Y
    );

    lv_obj_t *logo = lv_label_create(container);
    lv_obj_set_style_text_font(logo, &sourceTxLogoFont36, 0);
    lv_obj_set_style_text_color(logo, UiTheme::accent(), 0);
    lv_label_set_text(logo, SOURCETX_PRODUCT_NAME);
    lv_obj_align(logo, LV_ALIGN_TOP_MID, 0, 10);
    lv_obj_add_flag(logo, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(logo, 14);
    lv_obj_add_event_cb(logo, handleLogoInput, LV_EVENT_ALL, nullptr);

    lv_obj_t *tagline = lv_label_create(container);
    lv_obj_set_style_text_font(tagline, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(tagline, UiTheme::muted(), 0);
    lv_label_set_text(tagline, "RC TRANSMITTER SYSTEM");
    lv_obj_align(tagline, LV_ALIGN_TOP_MID, 0, 50);

    lv_obj_t *details = lv_label_create(container);
    lv_obj_set_style_text_font(details, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(details, UiTheme::text(), 0);
    lv_obj_set_style_text_align(details, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(details, DisplayConfig_width() - 60);
    lv_label_set_text_fmt(
        details,
        "FIRMWARE  v%s\nBUILD  %s",
        SOURCETX_FIRMWARE_VERSION,
        SOURCETX_BUILD_DATE
    );
    lv_obj_align(details, LV_ALIGN_CENTER, 0, -8);

    for (int action = 0; action < ACTION_COUNT; action++) {
        buttons[action] = UiTheme::createPanel(container, UiTheme::button());
        lv_obj_set_size(buttons[action], 250, 36);
        lv_obj_align(
            buttons[action],
            LV_ALIGN_BOTTOM_MID,
            0,
            action == 0 ? -52 : -10
        );
        lv_obj_set_style_radius(
            buttons[action], UiTheme::cardRadius(), 0
        );
        lv_obj_set_style_border_width(buttons[action], 1, 0);
        lv_obj_add_flag(buttons[action], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            buttons[action],
            handleButtonInput,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)action)
        );

        buttonLabels[action] = lv_label_create(buttons[action]);
        lv_obj_set_style_text_font(
            buttonLabels[action], UiTheme::bodyFont(), 0
        );
        lv_label_set_text(buttonLabels[action], ACTION_LABELS[action]);
        lv_obj_center(buttonLabels[action]);
    }

    refreshSelection();
    UiAboutView_hide();
}

void UiAboutView_setActivateCallback(UiAboutView_ActivateFn callback) {
    activateCallback = callback;
}

void UiAboutView_setFocusCallback(UiAboutView_FocusFn callback) {
    focusCallback = callback;
}

void UiAboutView_show(int action) {
    selectedAction = action < 0
        ? 0
        : (action >= ACTION_COUNT ? ACTION_COUNT - 1 : action);
    pressedAction = -1;
    refreshSelection();
    UiTheme::setVisible(container, true);
}

void UiAboutView_hide() {
    pressedAction = -1;
    UiTheme::setVisible(container, false);
}

void UiAboutView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
    for (int action = 0; action < ACTION_COUNT; action++) {
        buttons[action] = nullptr;
        buttonLabels[action] = nullptr;
    }
    pressedAction = -1;
    selectedAction = 0;
}
