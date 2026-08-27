#include "UiChannelEditorView.h"

#include <stdint.h>
#include <stdlib.h>

#include "Config.h"
#include "DisplayConfig.h"
#include "UiChannelRail.h"
#include "UiTheme.h"

namespace {

constexpr int MAX_FIELDS = 3;
constexpr int MAX_TABS = 2;
constexpr int ACTION_COUNT = 3;
constexpr int LEFT_X = 8;
constexpr int LEFT_WIDTH = 136;
constexpr int RIGHT_X = 150;
int rightWidth() { return DisplayConfig_width() - RIGHT_X - 8; }
int viewHeight() { return DisplayConfig_height() - UI_CONTENT_Y; }

lv_obj_t *container = nullptr;
UiChannelRail channelRail;
lv_obj_t *contextLabel = nullptr;
lv_obj_t *liveLabel = nullptr;
lv_obj_t *liveMeter = nullptr;
lv_obj_t *tabButtons[MAX_TABS] = {nullptr};
lv_obj_t *tabLabels[MAX_TABS] = {nullptr};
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
int visibleTabCount = 0;
int selectedTabIndex = 0;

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

void refreshSelection() {
    UiChannelRail_setSelection(channelRail, selectedChannel, channelPaneFocused);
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
}

void handleChannelFocus(int action) {
    selectedChannel = action - UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE;
    channelPaneFocused = true;
    refreshSelection();
    if (focusCallback != nullptr) focusCallback(action);
}

void handleChannelActivate(int action) {
    if (activateCallback != nullptr) activateCallback(action);
}

void handleFieldInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_RELEASED) return;
    const int field = (int)(intptr_t)lv_event_get_user_data(event);
    if (field < 0 || field >= visibleFieldCount) return;
    if (code == LV_EVENT_PRESSED) {
        if (!channelPaneFocused && selectedFieldIndex == field) return;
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

void handleTabInput(lv_event_t *event) {
    if (
        lv_event_get_code(event) != LV_EVENT_RELEASED ||
        activateCallback == nullptr
    ) return;
    const int tab = (int)(intptr_t)lv_event_get_user_data(event);
    if (tab < 0 || tab >= visibleTabCount) return;
    if (!releaseInside(event, tabButtons[tab])) return;
    selectedTabIndex = tab;
    activateCallback(UI_CHANNEL_EDITOR_ACTION_TAB_BASE + tab);
}

void showInternal(
    int channelIndex,
    bool channelFocused,
    const char *const tabs[],
    int tabCount,
    int activeTab,
    const UiValueEditorField fields[],
    int fieldCount,
    int selectedField,
    const UiValueEditorActions &actions
);

}  // namespace

void UiChannelEditorView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DisplayConfig_width(), viewHeight());

    UiChannelRail_begin(
        channelRail,
        container,
        LEFT_X,
        7,
        29,
        LEFT_WIDTH,
        viewHeight() - 37,
        UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE,
        false,
        handleChannelActivate,
        handleChannelFocus
    );

    contextLabel = lv_label_create(container);
    lv_obj_set_style_text_font(contextLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(contextLabel, UiTheme::text(), 0);
    lv_obj_align(contextLabel, LV_ALIGN_TOP_LEFT, RIGHT_X + 10, 7);

    liveLabel = lv_label_create(container);
    lv_obj_set_style_text_font(liveLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(liveLabel, UiTheme::muted(), 0);
    lv_obj_set_width(liveLabel, rightWidth() - 72);
    lv_obj_set_style_text_align(liveLabel, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(liveLabel, RIGHT_X + 64, 7);

    liveMeter = lv_bar_create(container);
    lv_bar_set_range(liveMeter, -100, 100);
    lv_bar_set_mode(liveMeter, LV_BAR_MODE_SYMMETRICAL);
    lv_obj_set_pos(liveMeter, RIGHT_X + 10, 29);
    lv_obj_set_size(liveMeter, rightWidth() - 20, 4);
    lv_obj_set_style_bg_color(liveMeter, UiTheme::track(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(liveMeter, UiTheme::accent(), LV_PART_INDICATOR);
    lv_obj_set_style_radius(liveMeter, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(liveMeter, 0, LV_PART_INDICATOR);

    for (int tab = 0; tab < MAX_TABS; tab++) {
        tabButtons[tab] = UiTheme::createPanel(container, UiTheme::button());
        lv_obj_add_flag(tabButtons[tab], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            tabButtons[tab], handleTabInput, LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)tab));
        tabLabels[tab] = lv_label_create(tabButtons[tab]);
        lv_obj_set_style_text_font(tabLabels[tab], UiTheme::bodyFont(), 0);
        lv_obj_center(tabLabels[tab]);
        UiTheme::setVisible(tabButtons[tab], false);
    }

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
        lv_obj_set_width(fieldValues[field], rightWidth() / 2);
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
        lv_obj_set_ext_click_area(actionButtons[index], 4);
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
    showInternal(
        channelIndex, channelFocused, nullptr, 0, 0,
        fields, fieldCount, selectedField, actions);
}

void UiChannelEditorView_showTabbed(
    int channelIndex,
    bool channelFocused,
    const char *const tabs[],
    int tabCount,
    int selectedTab,
    const UiValueEditorField fields[],
    int fieldCount,
    int selectedField,
    const UiValueEditorActions &actions
) {
    showInternal(
        channelIndex, channelFocused, tabs, tabCount, selectedTab,
        fields, fieldCount, selectedField, actions);
}

namespace {

void showInternal(
    int channelIndex,
    bool channelFocused,
    const char *const tabs[],
    int tabCount,
    int activeTab,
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

    visibleTabCount = constrain(tabCount, 0, MAX_TABS);
    selectedTabIndex = constrain(activeTab, 0, visibleTabCount > 0 ? visibleTabCount - 1 : 0);
    const int tabGap = UiTheme::cardGap();
    const int tabWidth = visibleTabCount > 0
        ? (rightWidth() - tabGap * (visibleTabCount - 1)) / visibleTabCount
        : 0;
    for (int tab = 0; tab < MAX_TABS; tab++) {
        const bool visible = tabs != nullptr && tab < visibleTabCount;
        UiTheme::setVisible(tabButtons[tab], visible);
        if (!visible) continue;
        lv_obj_set_pos(tabButtons[tab], RIGHT_X + tab * (tabWidth + tabGap), 42);
        lv_obj_set_size(tabButtons[tab], tabWidth, 34);
        UiTheme::styleButton(tabButtons[tab], tab == selectedTabIndex, false);
        lv_obj_set_style_text_color(tabLabels[tab], UiTheme::text(), 0);
        lv_label_set_text(tabLabels[tab], tabs[tab] != nullptr ? tabs[tab] : "");
        lv_obj_center(tabLabels[tab]);
    }

    lv_label_set_text_fmt(contextLabel, "CH%02d", selectedChannel + 1);

    const int fieldsY = visibleTabCount > 0 ? 84 : 42;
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
        lv_obj_set_size(fieldCards[field], rightWidth(), rowHeight);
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
            lv_obj_set_size(fieldMeters[field], rightWidth() - 28, 4);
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
        ? (rightWidth() - actionGap * (visibleActions - 1)) / visibleActions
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

}  // namespace

void UiChannelEditorView_updateLive(int outputPercent) {
    if (container == nullptr || lv_obj_has_flag(container, LV_OBJ_FLAG_HIDDEN)) {
        return;
    }
    const int value = constrain(outputPercent, -100, 100);
    lv_label_set_text_fmt(liveLabel, "LIVE  %+d%%", value);
    lv_bar_set_value(liveMeter, value, LV_ANIM_OFF);
}

void UiChannelEditorView_hide() {
    if (container == nullptr) return;
    UiChannelRail_resetScroll(channelRail);
    UiTheme::setVisible(container, false);
}

void UiChannelEditorView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
    UiChannelRail_release(channelRail);
    contextLabel = nullptr;
    liveLabel = nullptr;
    liveMeter = nullptr;
    for (int tab = 0; tab < MAX_TABS; tab++) {
        tabButtons[tab] = nullptr;
        tabLabels[tab] = nullptr;
    }
    for (int field = 0; field < MAX_FIELDS; field++) {
        fieldCards[field] = nullptr;
        fieldLabels[field] = nullptr;
        fieldValues[field] = nullptr;
        fieldMeters[field] = nullptr;
    }
    for (int action = 0; action < ACTION_COUNT; action++) {
        actionButtons[action] = nullptr;
        actionLabels[action] = nullptr;
    }
    visibleFieldCount = 0;
    visibleTabCount = 0;
}
