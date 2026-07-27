#include "UiChannelEditorView.h"

#include <stdint.h>

#include "Config.h"
#include "DisplayConfig.h"
#include "UiTheme.h"

namespace {

constexpr int MAX_FIELDS = 3;
constexpr int ACTION_COUNT = 3;
constexpr int CHANNEL_ROW_HEIGHT = 30;
constexpr int LEFT_X = 8;
constexpr int LEFT_WIDTH = 136;
constexpr int RIGHT_X = 150;
constexpr int RIGHT_WIDTH = DISPLAY_WIDTH - RIGHT_X - 8;
constexpr int VIEW_HEIGHT = DISPLAY_HEIGHT - UI_CONTENT_Y;

lv_obj_t *container = nullptr;
lv_obj_t *channelViewport = nullptr;
lv_obj_t *channelRows[CRSF_CHANNEL_COUNT] = {nullptr};
lv_obj_t *channelLabels[CRSF_CHANNEL_COUNT] = {nullptr};
lv_obj_t *contextLabel = nullptr;
lv_obj_t *fieldCards[MAX_FIELDS] = {nullptr};
lv_obj_t *fieldLabels[MAX_FIELDS] = {nullptr};
lv_obj_t *fieldValues[MAX_FIELDS] = {nullptr};
lv_obj_t *fieldMeters[MAX_FIELDS] = {nullptr};
lv_obj_t *actionButtons[ACTION_COUNT] = {nullptr};
lv_obj_t *actionLabels[ACTION_COUNT] = {nullptr};

UiChannelEditorView_ActivateFn activateCallback = nullptr;
UiChannelEditorView_FocusFn focusCallback = nullptr;
int selectedChannel = 0;
int selectedFieldIndex = 0;
int visibleFieldCount = 0;
bool channelPaneFocused = true;

bool releaseInside(lv_event_t *event, lv_obj_t *object) {
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr || object == nullptr) return false;
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(object, &area);
    return
        point.x >= area.x1 && point.x <= area.x2 &&
        point.y >= area.y1 && point.y <= area.y2;
}

void ensureChannelVisible() {
    if (channelViewport == nullptr) return;
    const int top = selectedChannel * CHANNEL_ROW_HEIGHT;
    const int bottom = top + CHANNEL_ROW_HEIGHT;
    const int viewportHeight = lv_obj_get_height(channelViewport);
    int scrollY = lv_obj_get_scroll_y(channelViewport);
    if (scrollY < 0) scrollY = 0;
    if (top < scrollY) {
        lv_obj_scroll_to_y(channelViewport, top, LV_ANIM_OFF);
    } else if (bottom > scrollY + viewportHeight) {
        lv_obj_scroll_to_y(
            channelViewport,
            bottom - viewportHeight,
            LV_ANIM_OFF
        );
    }
}

void refreshSelection() {
    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        const bool selected = channel == selectedChannel;
        lv_obj_set_style_bg_color(
            channelRows[channel],
            selected ? UiTheme::surfaceSelected() : UiTheme::surface(),
            0
        );
        lv_obj_set_style_text_color(
            channelLabels[channel],
            selected ? UiTheme::text() : UiTheme::muted(),
            0
        );
    }
    for (int field = 0; field < visibleFieldCount; field++) {
        const bool selected =
            !channelPaneFocused && field == selectedFieldIndex;
        UiTheme::styleCard(fieldCards[field], selected);
        lv_obj_set_style_text_color(
            fieldLabels[field],
            selected ? UiTheme::accentSoft() : UiTheme::muted(),
            0
        );
    }
    ensureChannelVisible();
}

void handleChannelInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (
        code != LV_EVENT_PRESSED &&
        code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST
    ) return;
    const int channel = (int)(intptr_t)lv_event_get_user_data(event);
    if (channel < 0 || channel >= CRSF_CHANNEL_COUNT) return;
    if (code == LV_EVENT_PRESSED) {
        selectedChannel = channel;
        channelPaneFocused = true;
        refreshSelection();
        if (focusCallback != nullptr) {
            focusCallback(UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE + channel);
        }
        return;
    }
    if (
        code == LV_EVENT_RELEASED &&
        releaseInside(event, channelRows[channel]) &&
        activateCallback != nullptr
    ) {
        activateCallback(UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE + channel);
    }
}

void handleFieldInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_RELEASED) return;
    const int field = (int)(intptr_t)lv_event_get_user_data(event);
    if (field < 0 || field >= visibleFieldCount) return;
    if (code == LV_EVENT_PRESSED) {
        selectedFieldIndex = field;
        channelPaneFocused = false;
        refreshSelection();
        if (focusCallback != nullptr) focusCallback(field);
        return;
    }
    if (
        releaseInside(event, fieldCards[field]) &&
        activateCallback != nullptr
    ) activateCallback(field);
}

void handleActionInput(lv_event_t *event) {
    if (
        lv_event_get_code(event) != LV_EVENT_RELEASED ||
        activateCallback == nullptr
    ) return;
    lv_obj_t *target = lv_event_get_current_target_obj(event);
    if (!releaseInside(event, target)) return;
    const int action = (int)(intptr_t)lv_event_get_user_data(event);
    activateCallback(action);
}

}  // namespace

void UiChannelEditorView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DISPLAY_WIDTH, VIEW_HEIGHT);

    lv_obj_t *channelTitle = lv_label_create(container);
    lv_obj_set_style_text_font(channelTitle, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(channelTitle, UiTheme::muted(), 0);
    lv_obj_set_width(channelTitle, LEFT_WIDTH);
    lv_obj_set_style_text_align(channelTitle, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(channelTitle, "CHANNELS");
    lv_obj_set_pos(channelTitle, LEFT_X, 7);

    channelViewport = UiTheme::createPanel(container, UiTheme::surface());
    lv_obj_set_pos(channelViewport, LEFT_X, 29);
    lv_obj_set_size(channelViewport, LEFT_WIDTH, VIEW_HEIGHT - 37);
    UiTheme::styleCard(channelViewport, false);
    lv_obj_set_style_clip_corner(channelViewport, true, 0);
    lv_obj_add_flag(channelViewport, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(channelViewport, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    lv_obj_clear_flag(channelViewport, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(channelViewport, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(channelViewport, LV_SCROLLBAR_MODE_AUTO);

    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        channelRows[channel] = UiTheme::createPanel(
            channelViewport,
            UiTheme::surface()
        );
        lv_obj_set_pos(channelRows[channel], 1, channel * CHANNEL_ROW_HEIGHT);
        lv_obj_set_size(channelRows[channel], LEFT_WIDTH - 2, CHANNEL_ROW_HEIGHT);
        lv_obj_set_style_radius(channelRows[channel], 0, 0);
        lv_obj_set_style_border_color(channelRows[channel], UiTheme::border(), 0);
        lv_obj_set_style_border_side(
            channelRows[channel],
            LV_BORDER_SIDE_BOTTOM,
            0
        );
        lv_obj_set_style_border_width(
            channelRows[channel],
            channel + 1 < CRSF_CHANNEL_COUNT ? 1 : 0,
            0
        );
        lv_obj_add_flag(channelRows[channel], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            channelRows[channel],
            handleChannelInput,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)channel)
        );

        channelLabels[channel] = lv_label_create(channelRows[channel]);
        lv_obj_set_style_text_font(
            channelLabels[channel],
            UiTheme::bodyFont(),
            0
        );
        lv_label_set_text_fmt(channelLabels[channel], "CH%02d", channel + 1);
        lv_obj_align(channelLabels[channel], LV_ALIGN_LEFT_MID, 12, 0);
    }

    contextLabel = lv_label_create(container);
    lv_obj_set_style_text_font(contextLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(contextLabel, UiTheme::text(), 0);
    lv_obj_align(contextLabel, LV_ALIGN_TOP_LEFT, RIGHT_X + 10, 7);

    for (int field = 0; field < MAX_FIELDS; field++) {
        fieldCards[field] = UiTheme::createPanel(container, UiTheme::surface());
        UiTheme::styleCard(fieldCards[field], false);
        lv_obj_add_flag(fieldCards[field], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            fieldCards[field],
            handleFieldInput,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)field)
        );

        fieldLabels[field] = lv_label_create(fieldCards[field]);
        lv_obj_set_style_text_font(fieldLabels[field], UiTheme::bodyFont(), 0);

        fieldValues[field] = lv_label_create(fieldCards[field]);
        lv_obj_set_style_text_font(fieldValues[field], UiTheme::titleFont(), 0);
        lv_obj_set_style_text_color(fieldValues[field], UiTheme::text(), 0);
        lv_obj_set_width(fieldValues[field], RIGHT_WIDTH / 2);
        lv_obj_set_style_text_align(
            fieldValues[field],
            LV_TEXT_ALIGN_RIGHT,
            0
        );

        fieldMeters[field] = lv_bar_create(fieldCards[field]);
        lv_bar_set_range(fieldMeters[field], -100, 100);
        lv_bar_set_mode(fieldMeters[field], LV_BAR_MODE_SYMMETRICAL);
        lv_obj_set_style_bg_color(
            fieldMeters[field],
            UiTheme::track(),
            LV_PART_MAIN
        );
        lv_obj_set_style_bg_color(
            fieldMeters[field],
            UiTheme::accent(),
            LV_PART_INDICATOR
        );
        lv_obj_set_style_radius(fieldMeters[field], 0, LV_PART_MAIN);
        lv_obj_set_style_radius(fieldMeters[field], 0, LV_PART_INDICATOR);
    }

    const int actionIds[ACTION_COUNT] = {
        UI_VALUE_ACTION_DECREMENT,
        UI_VALUE_ACTION_SAVE,
        UI_VALUE_ACTION_INCREMENT
    };
    for (int index = 0; index < ACTION_COUNT; index++) {
        actionButtons[index] = UiTheme::createPanel(
            container,
            UiTheme::button()
        );
        UiTheme::styleButton(actionButtons[index], false, false);
        lv_obj_add_flag(actionButtons[index], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            actionButtons[index],
            handleActionInput,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)actionIds[index])
        );
        actionLabels[index] = lv_label_create(actionButtons[index]);
        lv_obj_set_style_text_font(
            actionLabels[index],
            UiTheme::titleFont(),
            0
        );
        lv_obj_set_style_text_color(actionLabels[index], UiTheme::text(), 0);
        lv_obj_center(actionLabels[index]);
    }

    UiChannelEditorView_hide();
}

void UiChannelEditorView_setActivateCallback(
    UiChannelEditorView_ActivateFn callback
) {
    activateCallback = callback;
}

void UiChannelEditorView_setFocusCallback(
    UiChannelEditorView_FocusFn callback
) {
    focusCallback = callback;
}

void UiChannelEditorView_show(
    int channelIndex,
    bool channelFocused,
    const UiValueEditorField fields[],
    int fieldCount,
    int selectedField,
    const UiValueEditorActions &actions
) {
    if (container == nullptr) return;
    selectedChannel = constrain(channelIndex, 0, CRSF_CHANNEL_COUNT - 1);
    channelPaneFocused = channelFocused;
    if (fieldCount < 0) fieldCount = 0;
    if (fieldCount > MAX_FIELDS) fieldCount = MAX_FIELDS;
    visibleFieldCount = fieldCount;
    selectedFieldIndex = constrain(selectedField, 0, fieldCount > 0 ? fieldCount - 1 : 0);

    lv_label_set_text_fmt(contextLabel, "CH%02d", selectedChannel + 1);

    constexpr int fieldsY = 34;
    constexpr int fieldsBottom = 226;
    const int gap = UiTheme::cardGap();
    const int fieldArea = fieldsBottom - fieldsY;
    const int rowHeight = fieldCount > 0
        ? (fieldArea - gap * (fieldCount - 1)) / fieldCount
        : 0;
    for (int field = 0; field < MAX_FIELDS; field++) {
        const bool visible = fields != nullptr && field < fieldCount;
        UiTheme::setVisible(fieldCards[field], visible);
        if (!visible) continue;
        lv_obj_set_pos(
            fieldCards[field],
            RIGHT_X,
            fieldsY + field * (rowHeight + gap)
        );
        lv_obj_set_size(fieldCards[field], RIGHT_WIDTH, rowHeight);
        lv_label_set_text(
            fieldLabels[field],
            fields[field].label != nullptr ? fields[field].label : ""
        );
        lv_label_set_text(
            fieldValues[field],
            fields[field].value != nullptr ? fields[field].value : ""
        );
        lv_obj_align(fieldLabels[field], LV_ALIGN_LEFT_MID, 14, -4);
        lv_obj_align(fieldValues[field], LV_ALIGN_RIGHT_MID, -14, -4);
        UiTheme::setVisible(fieldMeters[field], fields[field].showMeter);
        if (fields[field].showMeter) {
            lv_obj_set_size(fieldMeters[field], RIGHT_WIDTH - 28, 4);
            lv_obj_align(fieldMeters[field], LV_ALIGN_BOTTOM_MID, 0, -6);
            lv_bar_set_value(
                fieldMeters[field],
                constrain(fields[field].meterValue, -100, 100),
                LV_ANIM_OFF
            );
        }
    }

    const char *actionText[ACTION_COUNT] = {
        actions.left,
        actions.center,
        actions.right
    };
    int visibleActions = 0;
    for (int index = 0; index < ACTION_COUNT; index++) {
        if (actionText[index] != nullptr && actionText[index][0] != '\0') {
            visibleActions++;
        }
    }
    constexpr int actionY = 234;
    constexpr int actionHeight = 42;
    const int actionGap = UiTheme::cardGap();
    const int actionWidth = visibleActions > 0
        ? (RIGHT_WIDTH - actionGap * (visibleActions - 1)) / visibleActions
        : 0;
    int visibleIndex = 0;
    for (int index = 0; index < ACTION_COUNT; index++) {
        const bool visible =
            actionText[index] != nullptr && actionText[index][0] != '\0';
        UiTheme::setVisible(actionButtons[index], visible);
        if (!visible) continue;
        lv_obj_set_pos(
            actionButtons[index],
            RIGHT_X + visibleIndex * (actionWidth + actionGap),
            actionY
        );
        lv_obj_set_size(actionButtons[index], actionWidth, actionHeight);
        lv_label_set_text(actionLabels[index], actionText[index]);
        lv_obj_center(actionLabels[index]);
        visibleIndex++;
    }

    refreshSelection();
    UiTheme::setVisible(container, true);
}

void UiChannelEditorView_hide() {
    UiTheme::setVisible(container, false);
}
