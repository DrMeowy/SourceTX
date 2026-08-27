#include "UiDashboardTouchView.h"

#include <stdint.h>
#include <string.h>

#include "DisplayConfig.h"
#include "TouchControlManager.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_14);
LV_FONT_DECLARE(lv_font_montserrat_20);

namespace {

enum Action : int {
    ACTION_EDIT = 100,
    ACTION_ADD_BUTTON,
    ACTION_ADD_2POS,
    ACTION_ADD_3POS,
    ACTION_DONE,
    ACTION_CLEAR,
    ACTION_CANCEL_CHANNEL,
    ACTION_REMOVE_BASE = 200,
    ACTION_PICK_CHANNEL_BASE = 300
};

lv_obj_t *root = nullptr;
lv_obj_t *controlCards[TOUCH_CONTROL_COUNT] = {nullptr};
lv_obj_t *controlLabels[TOUCH_CONTROL_COUNT] = {nullptr};
UiDashboardTouchView_SwipeFn swipeCallback = nullptr;
bool customizeMode = false;
bool channelPickerMode = false;
TouchControlType pendingType = TOUCH_CONTROL_MOMENTARY;
int viewWidth = 0;
int viewHeight = 0;
bool swipeTracking = false;
lv_point_t swipeStart = {0, 0};

void rebuild();

void handleSwipeInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING &&
        code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST) return;
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr) return;
    if (code == LV_EVENT_PRESS_LOST) {
        swipeTracking = false;
        return;
    }

    lv_point_t point;
    lv_indev_get_point(indev, &point);
    if (code == LV_EVENT_PRESSED) {
        swipeStart = point;
        swipeTracking = true;
        return;
    }
    if (!swipeTracking) return;

    int dx = point.x - swipeStart.x;
    int dy = point.y - swipeStart.y;
    const int horizontalDistance = dx < 0 ? -dx : dx;
    const int verticalDistance = dy < 0 ? -dy : dy;
    if (horizontalDistance >= 28 &&
        horizontalDistance > verticalDistance + 8) {
        swipeTracking = false;
        customizeMode = false;
        channelPickerMode = false;
        lv_indev_wait_release(indev);
        lv_event_stop_processing(event);
        if (swipeCallback != nullptr) swipeCallback();
    } else if (code == LV_EVENT_RELEASED) {
        swipeTracking = false;
    }
}

lv_obj_t *card(lv_obj_t *parent, int x, int y, int width, int height) {
    lv_obj_t *object = UiTheme::createPanel(parent, UiTheme::surfaceSelected());
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, height);
    lv_obj_set_style_radius(object, UiTheme::cardRadius(), 0);
    lv_obj_set_style_border_width(object, 1, 0);
    lv_obj_set_style_border_color(object, UiTheme::border(), 0);
    lv_obj_add_flag(object, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(object, handleSwipeInput, LV_EVENT_ALL, nullptr);
    return object;
}

void labelCentered(lv_obj_t *parent, const char *text, const lv_font_t *font) {
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, UiTheme::text(), 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(label);
}

void refreshControl(uint8_t index) {
    if (index >= TOUCH_CONTROL_COUNT || controlCards[index] == nullptr) return;
    const TouchControlLayout layout = TouchControlManager_layout();
    const TouchControlConfig &control = layout.controls[index];
    if (!control.enabled) return;
    const uint8_t state = TouchControlManager_state(index);

    lv_obj_set_style_bg_color(
        controlCards[index],
        state == 0 ? UiTheme::surfaceSelected()
            : state == 1 ? UiTheme::accent()
            : UiTheme::warning(),
        0
    );
    if (controlLabels[index] != nullptr) {
        const int8_t outputChannel =
            TouchControlManager_outputChannel(index);
        const char *stateText = "OFF";
        if (control.type == TOUCH_CONTROL_MOMENTARY) {
            stateText = state ? "ACTIVE" : "BUTTON";
        } else if (control.type == TOUCH_CONTROL_TOGGLE_2POS) {
            stateText = state ? "ON" : "OFF";
        } else if (control.type == TOUCH_CONTROL_TOGGLE_3POS) {
            stateText = state == 0 ? "OFF" : state == 1 ? "ON" : "ON 2";
        }
        if (outputChannel >= 0) {
            lv_label_set_text_fmt(
                controlLabels[index],
                "CH%u\n%s",
                (unsigned)outputChannel + 1U,
                stateText
            );
        } else {
            lv_label_set_text_fmt(
                controlLabels[index],
                "UNMAPPED\n%s",
                stateText
            );
        }
    }
}

void handleAction(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const int action = (int)(intptr_t)lv_event_get_user_data(event);
    if (action == ACTION_EDIT) {
        customizeMode = true;
        channelPickerMode = false;
    } else if (action == ACTION_DONE) {
        customizeMode = false;
        channelPickerMode = false;
    }
    else if (action == ACTION_CLEAR) TouchControlManager_clear();
    else if (action == ACTION_ADD_BUTTON) {
        pendingType = TOUCH_CONTROL_MOMENTARY;
        channelPickerMode = true;
    } else if (action == ACTION_ADD_2POS) {
        pendingType = TOUCH_CONTROL_TOGGLE_2POS;
        channelPickerMode = true;
    } else if (action == ACTION_ADD_3POS) {
        pendingType = TOUCH_CONTROL_TOGGLE_3POS;
        channelPickerMode = true;
    } else if (action == ACTION_CANCEL_CHANNEL) {
        channelPickerMode = false;
    } else if (action >= ACTION_REMOVE_BASE &&
        action < ACTION_REMOVE_BASE + TOUCH_CONTROL_COUNT) {
        TouchControlManager_remove(action - ACTION_REMOVE_BASE);
    } else if (action >= ACTION_PICK_CHANNEL_BASE &&
        action < ACTION_PICK_CHANNEL_BASE + CRSF_CHANNEL_COUNT) {
        const uint8_t outputChannel = action - ACTION_PICK_CHANNEL_BASE;
        if (TouchControlManager_addAtOutputChannel(
                pendingType,
                outputChannel
            )) {
            channelPickerMode = false;
        }
    }
    rebuild();
}

void handleControl(lv_event_t *event) {
    const uint8_t index = (uint8_t)(intptr_t)lv_event_get_user_data(event);
    const TouchControlLayout layout = TouchControlManager_layout();
    if (index >= TOUCH_CONTROL_COUNT || !layout.controls[index].enabled) return;
    const TouchControlType type = layout.controls[index].type;
    const lv_event_code_t code = lv_event_get_code(event);
    if (type == TOUCH_CONTROL_MOMENTARY) {
        if (code == LV_EVENT_PRESSED) {
            TouchControlManager_setMomentary(index, true);
            refreshControl(index);
        } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
            TouchControlManager_setMomentary(index, false);
            refreshControl(index);
        }
    } else if (type == TOUCH_CONTROL_TOGGLE_2POS &&
        code == LV_EVENT_CLICKED) {
        TouchControlManager_toggle2Pos(index);
        refreshControl(index);
    } else if (type == TOUCH_CONTROL_TOGGLE_3POS &&
        code == LV_EVENT_CLICKED) {
        TouchControlManager_set3Pos(
            index,
            (TouchControlManager_state(index) + 1) % 3
        );
        refreshControl(index);
    }
}

void addActionButton(
    int x,
    int y,
    int width,
    int height,
    const char *text,
    int action
) {
    lv_obj_t *button = card(root, x, y, width, height);
    labelCentered(button, text, &lv_font_montserrat_10);
    lv_obj_add_event_cb(
        button,
        handleAction,
        LV_EVENT_CLICKED,
        reinterpret_cast<void *>((intptr_t)action)
    );
}

void buildTitle(const char *text) {
    lv_obj_t *title = lv_label_create(root);
    lv_label_set_text(title, text);
    lv_obj_set_style_text_font(title, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(title, UiTheme::text(), 0);
    lv_obj_set_pos(title, 14, 9);
}

void buildCustomizer() {
    buildTitle("CUSTOMIZE");
    const int margin = 10;
    const int gap = 5;
    const int addY = 38;
    const int addWidth = (viewWidth - margin * 2 - gap * 2) / 3;
    addActionButton(margin, addY, addWidth, 34, "+ BUTTON", ACTION_ADD_BUTTON);
    addActionButton(
        margin + addWidth + gap,
        addY,
        addWidth,
        34,
        "+ 2-POS",
        ACTION_ADD_2POS
    );
    addActionButton(
        margin + (addWidth + gap) * 2,
        addY,
        addWidth,
        34,
        "+ 3-POS",
        ACTION_ADD_3POS
    );

    const TouchControlLayout layout = TouchControlManager_layout();
    int visible = 0;
    for (uint8_t index = 0; index < TOUCH_CONTROL_COUNT; index++) {
        const TouchControlConfig &control = layout.controls[index];
        if (!control.enabled) continue;
        const int column = visible % 2;
        const int row = visible / 2;
        const int itemWidth = (viewWidth - margin * 2 - gap) / 2;
        lv_obj_t *item = card(
            root,
            margin + column * (itemWidth + gap),
            78 + row * 31,
            itemWidth,
            27
        );
        lv_obj_t *label = lv_label_create(item);
        const int8_t outputChannel =
            TouchControlManager_outputChannel(index);
        if (outputChannel >= 0) {
            lv_label_set_text_fmt(
                label,
                "CH%u  %s  x",
                (unsigned)outputChannel + 1U,
                TouchControlManager_typeName(control.type)
            );
        } else {
            lv_label_set_text_fmt(
                label,
                "UNMAPPED  %s  x",
                TouchControlManager_typeName(control.type)
            );
        }
        lv_obj_set_style_text_font(label, &lv_font_montserrat_10, 0);
        lv_obj_set_style_text_color(label, UiTheme::text(), 0);
        lv_obj_center(label);
        lv_obj_add_event_cb(
            item,
            handleAction,
            LV_EVENT_CLICKED,
            reinterpret_cast<void *>((intptr_t)(ACTION_REMOVE_BASE + index))
        );
        visible++;
    }

    addActionButton(margin, viewHeight - 38, 82, 28, "CLEAR", ACTION_CLEAR);
    addActionButton(
        viewWidth - margin - 82,
        viewHeight - 38,
        82,
        28,
        "DONE",
        ACTION_DONE
    );
}

void buildChannelPicker() {
    buildTitle("SELECT CHANNEL");
    lv_obj_t *typeLabel = lv_label_create(root);
    lv_label_set_text(typeLabel, TouchControlManager_typeName(pendingType));
    lv_obj_set_style_text_font(typeLabel, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(typeLabel, UiTheme::muted(), 0);
    lv_obj_align(typeLabel, LV_ALIGN_TOP_RIGHT, -12, 13);

    constexpr int margin = 10;
    constexpr int gap = 5;
    constexpr int columns = 4;
    const int itemWidth = (viewWidth - margin * 2 - gap * (columns - 1)) /
        columns;
    constexpr int itemHeight = 30;
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        const int column = channel % columns;
        const int row = channel / columns;
        lv_obj_t *button = card(
            root,
            margin + column * (itemWidth + gap),
            42 + row * (itemHeight + gap),
            itemWidth,
            itemHeight
        );
        const bool available =
            TouchControlManager_canUseOutputChannel(channel);
        lv_obj_set_style_bg_color(
            button,
            available ? UiTheme::surfaceSelected() : UiTheme::surface(),
            0
        );
        lv_obj_t *label = lv_label_create(button);
        lv_label_set_text_fmt(
            label,
            "CH%u%s",
            channel + 1,
            available ? "" : "  USED"
        );
        lv_obj_set_style_text_font(label, &lv_font_montserrat_10, 0);
        lv_obj_set_style_text_color(
            label,
            available ? UiTheme::text() : UiTheme::muted(),
            0
        );
        lv_obj_center(label);
        if (available) {
            lv_obj_add_event_cb(
                button,
                handleAction,
                LV_EVENT_CLICKED,
                reinterpret_cast<void *>((intptr_t)(
                    ACTION_PICK_CHANNEL_BASE + channel
                ))
            );
        }
    }
    addActionButton(
        (viewWidth - 90) / 2,
        viewHeight - 36,
        90,
        27,
        "CANCEL",
        ACTION_CANCEL_CHANNEL
    );
}

void buildControls() {
    buildTitle("TOUCH CHANNELS");
    addActionButton(viewWidth - 58, 7, 48, 25, "EDIT", ACTION_EDIT);
    const TouchControlLayout layout = TouchControlManager_layout();
    int visible = 0;
    constexpr int margin = 10;
    constexpr int gap = 7;
    const int itemWidth = (viewWidth - margin * 2 - gap) / 2;
    const int itemHeight = (viewHeight - 48 - gap * 3 - 10) / 4;

    for (uint8_t index = 0; index < TOUCH_CONTROL_COUNT; index++) {
        const TouchControlConfig &control = layout.controls[index];
        if (!control.enabled) continue;
        const int column = visible % 2;
        const int row = visible / 2;
        lv_obj_t *item = card(
            root,
            margin + column * (itemWidth + gap),
            40 + row * (itemHeight + gap),
            itemWidth,
            itemHeight
        );
        controlCards[index] = item;
        lv_obj_t *label = lv_label_create(item);
        controlLabels[index] = label;
        lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(label, UiTheme::text(), 0);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(label);
        lv_obj_add_event_cb(
            item,
            handleControl,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)index)
        );
        refreshControl(index);
        visible++;
    }
}

void buildEmpty() {
    buildTitle("TOUCH CHANNELS");
    lv_obj_t *message = lv_label_create(root);
    lv_label_set_text(message, "NO TOUCH CONTROLS");
    lv_obj_set_style_text_font(message, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(message, UiTheme::muted(), 0);
    lv_obj_align(message, LV_ALIGN_CENTER, 0, -25);
    addActionButton(
        (viewWidth - 130) / 2,
        viewHeight / 2 + 5,
        130,
        42,
        "CUSTOMIZE",
        ACTION_EDIT
    );
}

void rebuild() {
    if (root == nullptr) return;
    lv_obj_clean(root);
    memset(controlCards, 0, sizeof(controlCards));
    memset(controlLabels, 0, sizeof(controlLabels));
    if (channelPickerMode) buildChannelPicker();
    else if (customizeMode) buildCustomizer();
    else if (TouchControlManager_count() == 0) buildEmpty();
    else buildControls();
}

}  // namespace

void UiDashboardTouchView_begin(lv_obj_t *parent, int width, int height) {
    if (parent == nullptr || root != nullptr) return;
    viewWidth = width;
    viewHeight = height;
    root = UiTheme::createPanel(parent, UiTheme::surface());
    lv_obj_set_pos(root, 0, 0);
    lv_obj_set_size(root, width, height);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_radius(root, 0, 0);
    lv_obj_set_style_pad_all(root, 0, 0);
    lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(root, handleSwipeInput, LV_EVENT_ALL, nullptr);
    rebuild();
    UiDashboardTouchView_hide();
}

void UiDashboardTouchView_setSwipeCallback(
    UiDashboardTouchView_SwipeFn callback
) {
    swipeCallback = callback;
}

void UiDashboardTouchView_show() {
    if (root == nullptr) return;
    UiTheme::setVisible(root, true);
}

void UiDashboardTouchView_hide() {
    TouchControlManager_releaseMomentary();
    swipeTracking = false;
    UiTheme::setVisible(root, false);
}

bool UiDashboardTouchView_isVisible() {
    return root != nullptr && !lv_obj_has_flag(root, LV_OBJ_FLAG_HIDDEN);
}

void UiDashboardTouchView_reload() {
    customizeMode = false;
    channelPickerMode = false;
    rebuild();
}

void UiDashboardTouchView_release() {
    TouchControlManager_releaseMomentary();
    swipeTracking = false;
    if (root != nullptr) lv_obj_delete(root);
    root = nullptr;
    memset(controlCards, 0, sizeof(controlCards));
    memset(controlLabels, 0, sizeof(controlLabels));
}
