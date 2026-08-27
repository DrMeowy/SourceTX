#include "UiServoView.h"

#include <limits.h>
#include <stdio.h>

#include "ChannelValueUtils.h"
#include "ControlRouter.h"
#include "Config.h"
#include "DisplayConfig.h"
#include "OutputTestSafety.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_20);

static constexpr int CONTROL_COUNT = 2;

static lv_obj_t *container = nullptr;
static lv_obj_t *statusLabel = nullptr;
static lv_obj_t *cards[CONTROL_COUNT];
static lv_obj_t *nameLabels[CONTROL_COUNT];
static lv_obj_t *valueLabels[CONTROL_COUNT];
static lv_obj_t *meters[CONTROL_COUNT];
static lv_obj_t *centerMarks[CONTROL_COUNT];
static lv_obj_t *endpointLabels[CONTROL_COUNT];
static bool visible = false;
static int displayedChannels[CONTROL_COUNT] = {-2, -2};
static int displayedPercents[CONTROL_COUNT] = {INT_MIN, INT_MIN};
static uint8_t displayedNegativeEndpoints[CONTROL_COUNT] = {0, 0};
static uint8_t displayedPositiveEndpoints[CONTROL_COUNT] = {0, 0};
static bool displayedReversed[CONTROL_COUNT] = {false, false};
static int displayedThrottleState = -1;

static void invalidateDisplayedValues() {
    for (int control = 0; control < CONTROL_COUNT; control++) {
        displayedChannels[control] = -2;
        displayedPercents[control] = INT_MIN;
        displayedNegativeEndpoints[control] = 0;
        displayedPositiveEndpoints[control] = 0;
        displayedReversed[control] = false;
    }
    displayedThrottleState = -1;
}

void UiServoView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DisplayConfig_width(),
        DisplayConfig_contentHeight());

    const int margin = UiTheme::screenMargin();
    const int rowsY = DISPLAY_CLASS_SMALL ? 15 : 34;
    const int bottomMargin = DISPLAY_CLASS_SMALL ? 3 : 8;
    const int gap = UiTheme::cardGap();
    const int cardHeight =
        (DisplayConfig_contentHeight() - rowsY - bottomMargin - gap) /
        CONTROL_COUNT;
    const int cardWidth = DisplayConfig_width() - margin * 2;

    statusLabel = lv_label_create(container);
    lv_obj_set_style_text_font(statusLabel, UiTheme::bodyFont(), 0);
    lv_obj_align(
        statusLabel,
        LV_ALIGN_TOP_RIGHT,
        -margin,
        DISPLAY_CLASS_SMALL ? 1 : 10
    );

    for (int control = 0; control < CONTROL_COUNT; control++) {
        cards[control] = UiTheme::createPanel(container, UiTheme::surface());
        lv_obj_set_pos(cards[control], margin, rowsY + control * (cardHeight + gap));
        lv_obj_set_size(cards[control], cardWidth, cardHeight);
        UiTheme::styleCard(cards[control], false);

        nameLabels[control] = lv_label_create(cards[control]);
        lv_obj_set_style_text_font(
            nameLabels[control],
            UiTheme::titleFont(),
            0
        );
        lv_obj_set_style_text_color(
            nameLabels[control],
            control == 0 ? UiTheme::success() : UiTheme::coral(),
            0
        );
        lv_obj_set_pos(nameLabels[control], DISPLAY_CLASS_SMALL ? 6 : 16, 2);

        valueLabels[control] = lv_label_create(cards[control]);
        lv_obj_set_style_text_font(
            valueLabels[control],
            UiTheme::titleFont(),
            0
        );
        lv_obj_set_style_text_color(valueLabels[control], UiTheme::text(), 0);
        lv_obj_align(valueLabels[control], LV_ALIGN_TOP_RIGHT, DISPLAY_CLASS_SMALL ? -6 : -16, 2);

        meters[control] = lv_bar_create(cards[control]);
        lv_obj_set_pos(
            meters[control],
            DISPLAY_CLASS_SMALL ? 7 : 16,
            DISPLAY_CLASS_SMALL ? 14 : 39
        );
        lv_obj_set_size(
            meters[control],
            cardWidth - (DISPLAY_CLASS_SMALL ? 14 : 32),
            DISPLAY_CLASS_SMALL ? 6 : 15
        );
        lv_bar_set_range(meters[control], -1000, 1000);
        lv_bar_set_mode(meters[control], LV_BAR_MODE_SYMMETRICAL);
        lv_obj_set_style_bg_color(meters[control], UiTheme::track(), LV_PART_MAIN);
        lv_obj_set_style_border_width(meters[control], 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(meters[control], UiTheme::border(), LV_PART_MAIN);
        lv_obj_set_style_pad_all(meters[control], 1, LV_PART_MAIN);
        lv_obj_set_style_radius(meters[control], 0, LV_PART_MAIN);
        lv_obj_set_style_bg_color(
            meters[control],
            control == 0 ? UiTheme::success() : UiTheme::coral(),
            LV_PART_INDICATOR
        );
        lv_obj_set_style_radius(meters[control], 0, LV_PART_INDICATOR);

        centerMarks[control] = UiTheme::createPanel(cards[control], UiTheme::muted());
        lv_obj_set_pos(
            centerMarks[control],
            cardWidth / 2,
            DISPLAY_CLASS_SMALL ? 15 : 42
        );
        lv_obj_set_size(centerMarks[control], 1, DISPLAY_CLASS_SMALL ? 4 : 9);

        endpointLabels[control] = lv_label_create(cards[control]);
        lv_obj_set_style_text_font(endpointLabels[control], UiTheme::bodyFont(), 0);
        lv_obj_set_style_text_color(endpointLabels[control], UiTheme::muted(), 0);
        lv_obj_set_width(endpointLabels[control], cardWidth - 12);
        lv_obj_set_style_text_align(endpointLabels[control], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(
            endpointLabels[control],
            LV_ALIGN_BOTTOM_MID,
            0,
            DISPLAY_CLASS_SMALL ? -1 : -10
        );
    }

    UiServoView_hide();
}

void UiServoView_show() {
    invalidateDisplayedValues();
    visible = true;
    UiTheme::setVisible(container, true);
}

void UiServoView_hide() {
    visible = false;
    UiTheme::setVisible(container, false);
}

bool UiServoView_isVisible() {
    return visible;
}

void UiServoView_update(
    const ModelConfig &model,
    const RadioControlSettings &inputMap,
    const RcChannelState &channels
) {
    if (!visible || container == nullptr) return;

    const ControlRouteSnapshot route =
        ControlRouter_buildSnapshot(model, channels, inputMap);
    const int mappedChannels[CONTROL_COUNT] = {
        route.validation.steeringOutputChannel,
        route.validation.throttleOutputChannel
    };
    const int finalPercents[CONTROL_COUNT] = {
        route.steeringFinalPercent,
        route.throttleFinalPercent
    };
    const char *controlNames[CONTROL_COUNT] = {"STEERING", "THROTTLE"};
    int throttlePercent = 0;
    bool throttleMapped = false;

    for (int control = 0; control < CONTROL_COUNT; control++) {
        const int channel = mappedChannels[control];
        if (channel < 0) {
            if (displayedChannels[control] != -1) {
                lv_label_set_text_fmt(
                    nameLabels[control], "%s  --", controlNames[control]);
                lv_label_set_text(valueLabels[control], "UNMAPPED");
                lv_label_set_text(
                    endpointLabels[control], "NO OUTPUT CHANNEL");
                lv_bar_set_value(meters[control], 0, LV_ANIM_OFF);
                displayedChannels[control] = -1;
                displayedPercents[control] = INT_MIN;
            }
            continue;
        }

        const int percent = finalPercents[control];
        const ChannelConfig &config = model.channels[channel];
        const bool negativeUsesUpper = config.reversed;
        const uint8_t negativePercent =
            ChannelValueUtils_endpointPercent(config, negativeUsesUpper);
        const uint8_t positivePercent =
            ChannelValueUtils_endpointPercent(config, !negativeUsesUpper);

        if (displayedChannels[control] != channel) {
            lv_label_set_text_fmt(
                nameLabels[control],
                "%s  CH%02d",
                controlNames[control],
                channel + 1
            );
            displayedChannels[control] = channel;
            displayedPercents[control] = INT_MIN;
        }
        if (displayedNegativeEndpoints[control] != negativePercent ||
            displayedPositiveEndpoints[control] != positivePercent ||
            displayedReversed[control] != config.reversed) {
            lv_label_set_text_fmt(
                endpointLabels[control],
                control == 0
                    ? "LEFT %u%%  |  RIGHT %u%%%s"
                    : "BRAKE %u%%  |  FORWARD %u%%%s",
                negativePercent,
                positivePercent,
                config.reversed ? "  REV" : ""
            );
            displayedNegativeEndpoints[control] = negativePercent;
            displayedPositiveEndpoints[control] = positivePercent;
            displayedReversed[control] = config.reversed;
        }
        if (displayedPercents[control] != percent) {
            lv_label_set_text_fmt(valueLabels[control], "%+d%%", percent);
            lv_bar_set_value(meters[control], percent * 10, LV_ANIM_OFF);
            displayedPercents[control] = percent;
        }

        if (control == 1) {
            throttleMapped = true;
            throttlePercent = percent;
        }
    }

    const int throttleState = !throttleMapped
        ? 0
        : OutputTestSafety_isThrottleNeutral(throttlePercent) ? 1 : 2;
    if (throttleState == displayedThrottleState) return;
    displayedThrottleState = throttleState;

    if (throttleState == 0) {
        lv_label_set_text(statusLabel, "NO THR");
        lv_obj_set_style_text_color(statusLabel, UiTheme::warning(), 0);
    } else if (throttleState == 1) {
        lv_label_set_text(statusLabel, "NEUTRAL");
        lv_obj_set_style_text_color(statusLabel, UiTheme::success(), 0);
    } else {
        lv_label_set_text(statusLabel, "THR ACTIVE");
        lv_obj_set_style_text_color(statusLabel, UiTheme::warning(), 0);
    }
}

void UiServoView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
    statusLabel = nullptr;
    for (int control = 0; control < CONTROL_COUNT; control++) {
        cards[control] = nullptr;
        nameLabels[control] = nullptr;
        valueLabels[control] = nullptr;
        meters[control] = nullptr;
        centerMarks[control] = nullptr;
        endpointLabels[control] = nullptr;
    }
    invalidateDisplayedValues();
    visible = false;
}
