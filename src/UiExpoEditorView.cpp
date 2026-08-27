#include "UiExpoEditorView.h"

#include <stdint.h>

#include "ChannelValueUtils.h"
#include "Config.h"
#include "DisplayConfig.h"
#include "ModelManager.h"
#include "RadioInputMap.h"
#include "UiChannelRail.h"
#include "UiTheme.h"
#include "UiValueEditorView.h"

namespace {

constexpr int SAMPLE_COUNT = 17;
constexpr int LEFT_X = 8;
constexpr int LEFT_WIDTH = 136;
constexpr int RIGHT_X = 150;
int rightWidth() { return DisplayConfig_width() - RIGHT_X - 8; }
int viewHeight() { return DisplayConfig_height() - UI_CONTENT_Y; }

lv_obj_t *container = nullptr;
UiChannelRail channelRail;
lv_obj_t *rateButton = nullptr;
lv_obj_t *rateButtonLabel = nullptr;
lv_obj_t *expoButton = nullptr;
lv_obj_t *expoButtonLabel = nullptr;
lv_obj_t *negativeButton = nullptr;
lv_obj_t *negativeButtonLabel = nullptr;
lv_obj_t *positiveButton = nullptr;
lv_obj_t *positiveButtonLabel = nullptr;
lv_obj_t *chart = nullptr;
lv_chart_series_t *referenceSeries = nullptr;
lv_chart_series_t *responseSeries = nullptr;
lv_obj_t *valueLabel = nullptr;
UiExpoEditorView_ActivateFn activateCallback = nullptr;
int selectedChannel = 0;
bool rateSelected = true;
bool positiveSelected = true;

void sendAction(lv_event_t *event) {
    if (activateCallback == nullptr) return;
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_SHORT_CLICKED || code == LV_EVENT_LONG_PRESSED_REPEAT) {
        activateCallback((int)(intptr_t)lv_event_get_user_data(event));
    }
}

lv_obj_t *makeButton(
    lv_obj_t *parent,
    int x,
    int y,
    int width,
    int height,
    const char *text,
    int action
) {
    lv_obj_t *button = UiTheme::createPanel(parent, UiTheme::button());
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, width, height);
    UiTheme::styleButton(button, false, false);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        button,
        sendAction,
        LV_EVENT_ALL,
        reinterpret_cast<void *>((intptr_t)action)
    );
    // Make compact controls forgiving at their edges without changing the
    // visual layout or touching adjacent controls.
    lv_obj_set_ext_click_area(button, 4);
    lv_obj_t *label = lv_label_create(button);
    lv_obj_set_style_text_font(label, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(label, UiTheme::text(), 0);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    return button;
}

void refreshChannels() {
    UiChannelRail_setSelection(channelRail, selectedChannel, true);
}

void activateChannel(int action) {
    selectedChannel = constrain(action, 0, CRSF_CHANNEL_COUNT - 1);
    if (activateCallback != nullptr) activateCallback(action);
}

void refreshModeButtons() {
    UiTheme::styleButton(rateButton, rateSelected, false);
    UiTheme::styleButton(expoButton, !rateSelected, false);
    lv_obj_set_style_text_color(
        rateButtonLabel,
        rateSelected ? UiTheme::text() : UiTheme::muted(),
        0
    );
    lv_obj_set_style_text_color(
        expoButtonLabel,
        !rateSelected ? UiTheme::text() : UiTheme::muted(),
        0
    );
    UiTheme::styleButton(negativeButton, !positiveSelected, false);
    UiTheme::styleButton(positiveButton, positiveSelected, false);
    lv_obj_set_style_text_color(
        negativeButtonLabel,
        !positiveSelected ? UiTheme::text() : UiTheme::muted(), 0);
    lv_obj_set_style_text_color(
        positiveButtonLabel,
        positiveSelected ? UiTheme::text() : UiTheme::muted(), 0);
}

}  // namespace

void UiExpoEditorView_begin(lv_obj_t *parent) {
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
        0,
        true,
        activateChannel
    );

    const bool portrait = DisplayConfig_isPortrait();
    negativeButton = makeButton(
        container, RIGHT_X, 3, portrait ? 77 : 74, 29,
        "- SIDE", UI_DR_EXPO_ACTION_NEGATIVE
    );
    negativeButtonLabel = lv_obj_get_child(negativeButton, 0);
    positiveButton = makeButton(
        container, RIGHT_X + (portrait ? 83 : 80), 3,
        portrait ? 79 : 74, 29,
        "+ SIDE", UI_DR_EXPO_ACTION_POSITIVE
    );
    positiveButtonLabel = lv_obj_get_child(positiveButton, 0);
    rateButton = makeButton(
        container, portrait ? RIGHT_X : RIGHT_X + 160,
        portrait ? 36 : 3, portrait ? 77 : 74, 29,
        "DR", UI_DR_EXPO_ACTION_RATE
    );
    rateButtonLabel = lv_obj_get_child(rateButton, 0);
    expoButton = makeButton(
        container, portrait ? RIGHT_X + 83 : RIGHT_X + 240,
        portrait ? 36 : 3, portrait ? 79 : 74, 29,
        "EXPO", UI_DR_EXPO_ACTION_EXPO
    );
    expoButtonLabel = lv_obj_get_child(expoButton, 0);

    chart = lv_chart_create(container);
    lv_obj_set_pos(chart, RIGHT_X, portrait ? 73 : 38);
    lv_obj_set_size(chart, rightWidth(), portrait ? 250 : 187);
    lv_obj_set_style_bg_color(chart, UiTheme::surface(), 0);
    lv_obj_set_style_border_width(chart, 1, 0);
    lv_obj_set_style_border_color(chart, UiTheme::border(), 0);
    lv_obj_set_style_radius(chart, UiTheme::cardRadius(), 0);
    lv_obj_set_style_line_color(chart, UiTheme::track(), LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 1, LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 3, LV_PART_ITEMS);
    lv_obj_set_style_width(chart, 0, LV_PART_INDICATOR);
    lv_obj_set_style_height(chart, 0, LV_PART_INDICATOR);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, SAMPLE_COUNT);
    lv_chart_set_axis_range(chart, LV_CHART_AXIS_PRIMARY_Y, -100, 100);
    lv_chart_set_div_line_count(chart, 5, 5);

    referenceSeries = lv_chart_add_series(
        chart, UiTheme::muted(), LV_CHART_AXIS_PRIMARY_Y
    );
    responseSeries = lv_chart_add_series(
        chart, UiTheme::accent(), LV_CHART_AXIS_PRIMARY_Y
    );
    for (int sample = 0; sample < SAMPLE_COUNT; sample++) {
        const int input = -1000 + sample * 2000 / (SAMPLE_COUNT - 1);
        lv_chart_set_next_value(chart, referenceSeries, input / 10);
        lv_chart_set_next_value(chart, responseSeries, input / 10);
    }

    makeButton(
        container, portrait ? RIGHT_X : RIGHT_X + 18,
        portrait ? 330 : 233, portrait ? 42 : 64, 42,
        "-", UI_VALUE_ACTION_DECREMENT
    );

    lv_obj_t *valueCard = UiTheme::createPanel(container, UiTheme::surface());
    lv_obj_set_pos(valueCard, portrait ? RIGHT_X + 48 : RIGHT_X + 90,
        portrait ? 330 : 233);
    lv_obj_set_size(valueCard, portrait ? 66 : 142, 42);
    UiTheme::styleCard(valueCard, false);
    valueLabel = lv_label_create(valueCard);
    lv_obj_set_style_text_font(valueLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(valueLabel, UiTheme::text(), 0);
    lv_obj_center(valueLabel);

    makeButton(
        container, portrait ? RIGHT_X + 120 : RIGHT_X + 240,
        portrait ? 330 : 233, portrait ? 42 : 64, 42,
        "+", UI_VALUE_ACTION_INCREMENT
    );

    UiExpoEditorView_hide();
}

void UiExpoEditorView_setActivateCallback(UiExpoEditorView_ActivateFn callback) {
    activateCallback = callback;
}

void UiExpoEditorView_show(
    const ModelConfig &model,
    int channelIndex,
    bool editingRate,
    bool positiveSide
) {
    if (container == nullptr || chart == nullptr || responseSeries == nullptr) {
        return;
    }
    selectedChannel = constrain(channelIndex, 0, CRSF_CHANNEL_COUNT - 1);
    if (lv_obj_has_flag(container, LV_OBJ_FLAG_HIDDEN)) {
        UiChannelRail_resetScroll(channelRail);
    }
    rateSelected = editingRate;
    positiveSelected = positiveSide;
    const DirectionalChannelResponse &response =
        model.response[selectedChannel];
    const RadioControlSettings controls =
        ModelManager_getRadioControlSettings();
    const int8_t sourceSlot = RadioInputMap_sourceToSlot(
        model.channels[selectedChannel].source);
    const RadioInputFunction role = sourceSlot >= 0
        ? controls.inputs[sourceSlot].function
        : RADIO_INPUT_DISABLED;
    lv_label_set_text(negativeButtonLabel,
        role == RADIO_INPUT_THROTTLE ? "BRAKE" :
        (role == RADIO_INPUT_STEERING ? "LEFT" : "- SIDE"));
    lv_label_set_text(positiveButtonLabel,
        role == RADIO_INPUT_THROTTLE ? "FWD" :
        (role == RADIO_INPUT_STEERING ? "RIGHT" : "+ SIDE"));
    int32_t *values = lv_chart_get_series_y_array(chart, responseSeries);
    for (int sample = 0; sample < SAMPLE_COUNT; sample++) {
        const int input = -1000 + sample * 2000 / (SAMPLE_COUNT - 1);
        const bool positive = input >= 0;
        const uint8_t rate = positive
            ? response.positiveRatePercent
            : response.negativeRatePercent;
        const int8_t expo = positive
            ? response.positiveExpoPercent
            : response.negativeExpoPercent;
        values[sample] = ChannelValueUtils_applySignedExpo(input, expo) * rate /
            1000;
    }
    const uint8_t rate = positiveSelected
        ? response.positiveRatePercent
        : response.negativeRatePercent;
    const int8_t expo = positiveSelected
        ? response.positiveExpoPercent
        : response.negativeExpoPercent;
    if (rateSelected) {
        lv_label_set_text_fmt(valueLabel, "DR  %u%%", rate);
    } else {
        lv_label_set_text_fmt(valueLabel, "EXPO  %+d%%", expo);
    }
    refreshChannels();
    refreshModeButtons();
    lv_chart_refresh(chart);
    UiTheme::setVisible(container, true);
}

void UiExpoEditorView_hide() {
    // release() detaches the child pointers before asynchronous deletion.
    if (container == nullptr) return;
    UiChannelRail_resetScroll(channelRail);
    UiTheme::setVisible(container, false);
}

void UiExpoEditorView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
    UiChannelRail_release(channelRail);
    rateButton = nullptr;
    rateButtonLabel = nullptr;
    expoButton = nullptr;
    expoButtonLabel = nullptr;
    negativeButton = nullptr;
    negativeButtonLabel = nullptr;
    positiveButton = nullptr;
    positiveButtonLabel = nullptr;
    chart = nullptr;
    referenceSeries = nullptr;
    responseSeries = nullptr;
    valueLabel = nullptr;
}
