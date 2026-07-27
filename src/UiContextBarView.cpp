#include "UiContextBarView.h"

#include <stdint.h>

#include "DisplayConfig.h"
#include "UiGlobalActions.h"
#include "UiTheme.h"

namespace {

constexpr int ACTION_COUNT = 4;

lv_obj_t *container = nullptr;
lv_obj_t *buttons[ACTION_COUNT] = {nullptr};
lv_obj_t *labels[ACTION_COUNT] = {nullptr};
int actions[ACTION_COUNT] = {0};
bool enabled[ACTION_COUNT] = {false};
bool visible[ACTION_COUNT] = {false};
bool primary[ACTION_COUNT] = {false};
bool danger[ACTION_COUNT] = {false};
int pressedIndex = -1;
UiContextBarView_ActivateFn activateCallback = nullptr;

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

void styleButton(int index, bool pressed = false) {
    if (index < 0 || index >= ACTION_COUNT || buttons[index] == nullptr) return;
    UiTheme::styleButton(
        buttons[index],
        pressed,
        primary[index] && enabled[index]
    );
    lv_obj_set_style_text_color(
        labels[index],
        !enabled[index]
            ? UiTheme::muted()
            : (danger[index] ? UiTheme::danger() : UiTheme::text()),
        0
    );
    lv_obj_set_style_opa(
        buttons[index],
        enabled[index] ? LV_OPA_COVER : LV_OPA_50,
        0
    );
}

void refresh() {
    for (int index = 0; index < ACTION_COUNT; index++) {
        UiTheme::setVisible(buttons[index], visible[index]);
        if (!visible[index]) continue;
        if (enabled[index]) lv_obj_add_flag(buttons[index], LV_OBJ_FLAG_CLICKABLE);
        else lv_obj_remove_flag(buttons[index], LV_OBJ_FLAG_CLICKABLE);
        styleButton(index, false);
    }
}

void configure(
    int index,
    const char *text,
    int action,
    bool isVisible,
    bool isEnabled,
    bool isPrimary = false,
    bool isDanger = false
) {
    if (index < 0 || index >= ACTION_COUNT) return;
    actions[index] = action;
    visible[index] = isVisible;
    enabled[index] = isEnabled;
    primary[index] = isPrimary;
    danger[index] = isDanger;
    lv_label_set_text(labels[index], text == nullptr ? "" : text);
}

void clearConfiguration() {
    pressedIndex = -1;
    for (int index = 0; index < ACTION_COUNT; index++) {
        configure(index, "", 0, false, false);
    }
}

void handleButton(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (
        code != LV_EVENT_PRESSED &&
        code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST
    ) return;
    const int index = (int)(intptr_t)lv_event_get_user_data(event);
    if (index < 0 || index >= ACTION_COUNT || !enabled[index]) return;

    if (code == LV_EVENT_PRESSED) {
        pressedIndex = index;
        styleButton(index, true);
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        if (pressedIndex >= 0) styleButton(pressedIndex, false);
        pressedIndex = -1;
        return;
    }

    const bool activate = pressedIndex == index &&
        releaseInside(event, buttons[index]);
    styleButton(index, false);
    pressedIndex = -1;
    if (activate && activateCallback != nullptr) {
        activateCallback(actions[index]);
    }
}

void showConfigured() {
    refresh();
    UiTheme::setVisible(container, true);
}

}  // namespace

void UiContextBarView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;
    container = UiTheme::createPanel(parent, UiTheme::backgroundBottom());
    lv_obj_set_pos(container, 0, UI_DOCK_Y);
    lv_obj_set_size(container, DISPLAY_WIDTH, UI_DOCK_HEIGHT);
    lv_obj_set_style_border_width(container, 0, 0);
    lv_obj_set_style_radius(container, 0, 0);
    lv_obj_set_style_pad_all(container, 0, 0);
    lv_obj_clear_flag(container, LV_OBJ_FLAG_SCROLLABLE);

    const int margin = DISPLAY_CLASS_SMALL ? 2 : 8;
    const int gap = DISPLAY_CLASS_SMALL ? 2 : 6;
    const int buttonWidth =
        (DISPLAY_WIDTH - margin * 2 - gap * (ACTION_COUNT - 1)) /
        ACTION_COUNT;
    const int buttonHeight = UI_DOCK_HEIGHT - (DISPLAY_CLASS_SMALL ? 2 : 6);

    for (int index = 0; index < ACTION_COUNT; index++) {
        buttons[index] = UiTheme::createPanel(container, UiTheme::button());
        lv_obj_set_pos(
            buttons[index],
            margin + index * (buttonWidth + gap),
            DISPLAY_CLASS_SMALL ? 1 : 3
        );
        lv_obj_set_size(buttons[index], buttonWidth, buttonHeight);
        UiTheme::styleButton(buttons[index], false, false);
        lv_obj_add_event_cb(
            buttons[index],
            handleButton,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)index)
        );

        labels[index] = lv_label_create(buttons[index]);
        lv_obj_set_style_text_font(labels[index], UiTheme::bodyFont(), 0);
        lv_obj_center(labels[index]);
    }

    clearConfiguration();
    UiContextBarView_hide();
}

void UiContextBarView_setActivateCallback(UiContextBarView_ActivateFn callback) {
    activateCallback = callback;
}

void UiContextBarView_showSave() {
    clearConfiguration();
    configure(
        3,
        LV_SYMBOL_SAVE "  SAVE",
        UI_GLOBAL_ACTION_SAVE,
        true,
        true,
        true
    );
    showConfigured();
}

void UiContextBarView_showDone() {
    clearConfiguration();
    configure(3, "DONE", UI_GLOBAL_ACTION_SAVE, true, true, true);
    showConfigured();
}

void UiContextBarView_showModelSelect(
    bool createAvailable,
    bool pasteAvailable,
    bool deleteAvailable
) {
    clearConfiguration();
    configure(
        0, LV_SYMBOL_PLUS "  MODEL",
        UI_GLOBAL_ACTION_MODEL_NEW, true, createAvailable
    );
    configure(
        1, LV_SYMBOL_COPY "  COPY",
        UI_GLOBAL_ACTION_MODEL_COPY, true, true
    );
    configure(
        2, LV_SYMBOL_PASTE "  PASTE",
        UI_GLOBAL_ACTION_MODEL_PASTE, true, pasteAvailable
    );
    configure(
        3, LV_SYMBOL_TRASH "  DELETE",
        UI_GLOBAL_ACTION_MODEL_DELETE, true, deleteAvailable, false, true
    );
    showConfigured();
}

void UiContextBarView_hide() {
    pressedIndex = -1;
    UiTheme::setVisible(container, false);
}
