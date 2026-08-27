#include "UiOutputTestSafetyView.h"

#include <stdint.h>
#include <stdio.h>

#include "DisplayConfig.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_20);

static lv_obj_t *container = nullptr;
static lv_obj_t *titleLabel = nullptr;
static lv_obj_t *modeLabel = nullptr;
static lv_obj_t *throttleCard = nullptr;
static lv_obj_t *throttleLabel = nullptr;
static lv_obj_t *throttleValueLabel = nullptr;
static lv_obj_t *throttleBar = nullptr;
static lv_obj_t *throttleCenterMark = nullptr;
static lv_obj_t *stateCard = nullptr;
static lv_obj_t *stateLabel = nullptr;
static lv_obj_t *progressBar = nullptr;
static lv_obj_t *actionButton = nullptr;
static lv_obj_t *actionLabel = nullptr;
static bool visible = false;
static bool actionHeld = false;
static UiOutputTestSafetyView_ActivateFn activateCallback = nullptr;

static void handleAction(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        actionHeld = true;
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        actionHeld = false;
        return;
    }

    if (code == LV_EVENT_PRESSED && activateCallback != nullptr) {
        activateCallback(UI_OUTPUT_SAFETY_ACTION_RUN_CHECK);
    }
}

void UiOutputTestSafetyView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DisplayConfig_width(),
        DisplayConfig_contentHeight());

    const int margin = UiTheme::screenMargin();
#if DISPLAY_CLASS_SMALL
    const int titleY = 1;
    const int throttleY = 15;
    const int throttleHeight = 26;
    const int stateY = 45;
    const int stateHeight = 23;
    const int actionY = 72;
    const int actionHeight = 17;
#else
    const int titleY = 7;
    const int throttleY = 34;
    const int throttleHeight = 62;
    const int stateY = 108;
    const int stateHeight = 58;
    const int actionY = DisplayConfig_contentHeight() - 60;
    const int actionHeight = 48;
#endif
    const int cardWidth = DisplayConfig_width() - margin * 2;

    titleLabel = lv_label_create(container);
    lv_obj_set_style_text_font(
        titleLabel,
        UiTheme::titleFont(),
        0
    );
    lv_obj_set_style_text_color(titleLabel, UiTheme::text(), 0);
    lv_obj_set_pos(titleLabel, margin, titleY);
    lv_label_set_text(titleLabel, "SAFETY CHECK");

    modeLabel = lv_label_create(container);
    lv_obj_set_style_text_font(modeLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(modeLabel, UiTheme::warning(), 0);
    lv_obj_align(modeLabel, LV_ALIGN_TOP_RIGHT, -margin, DISPLAY_CLASS_SMALL ? 1 : 10);
    lv_label_set_text(modeLabel, "NO OUTPUT");

    throttleCard = UiTheme::createPanel(container, UiTheme::surface());
    lv_obj_set_pos(throttleCard, margin, throttleY);
    lv_obj_set_size(throttleCard, cardWidth, throttleHeight);
    UiTheme::styleCard(throttleCard, false);

    throttleLabel = lv_label_create(throttleCard);
    lv_obj_set_style_text_font(throttleLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(throttleLabel, UiTheme::muted(), 0);
    lv_obj_set_pos(throttleLabel, DISPLAY_CLASS_SMALL ? 6 : 16, 2);
    lv_label_set_text(throttleLabel, "THROTTLE");

    throttleValueLabel = lv_label_create(throttleCard);
    lv_obj_set_style_text_font(
        throttleValueLabel,
        UiTheme::titleFont(),
        0
    );
    lv_obj_set_style_text_color(throttleValueLabel, UiTheme::text(), 0);
    lv_obj_align(
        throttleValueLabel,
        LV_ALIGN_TOP_RIGHT,
        DISPLAY_CLASS_SMALL ? -6 : -16,
        2
    );

    throttleBar = lv_bar_create(throttleCard);
    lv_obj_set_pos(
        throttleBar,
        DISPLAY_CLASS_SMALL ? 7 : 16,
        DISPLAY_CLASS_SMALL ? 15 : 40
    );
    lv_obj_set_size(
        throttleBar,
        cardWidth - (DISPLAY_CLASS_SMALL ? 14 : 32),
        DISPLAY_CLASS_SMALL ? 6 : 16
    );
    lv_bar_set_range(throttleBar, -100, 100);
    lv_bar_set_mode(throttleBar, LV_BAR_MODE_SYMMETRICAL);
    lv_obj_set_style_bg_color(throttleBar, UiTheme::track(), LV_PART_MAIN);
    lv_obj_set_style_border_width(throttleBar, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(throttleBar, UiTheme::border(), LV_PART_MAIN);
    lv_obj_set_style_pad_all(throttleBar, 1, LV_PART_MAIN);
    lv_obj_set_style_bg_color(throttleBar, UiTheme::coral(), LV_PART_INDICATOR);
    lv_obj_set_style_radius(throttleBar, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(throttleBar, 0, LV_PART_INDICATOR);

    throttleCenterMark = UiTheme::createPanel(throttleCard, UiTheme::muted());
    lv_obj_set_pos(
        throttleCenterMark,
        cardWidth / 2,
        DISPLAY_CLASS_SMALL ? 16 : 43
    );
    lv_obj_set_size(throttleCenterMark, 1, DISPLAY_CLASS_SMALL ? 4 : 10);

    stateCard = UiTheme::createPanel(container, UiTheme::surface());
    lv_obj_set_pos(stateCard, margin, stateY);
    lv_obj_set_size(stateCard, cardWidth, stateHeight);
    UiTheme::styleCard(stateCard, false);

    stateLabel = lv_label_create(stateCard);
    lv_obj_set_style_text_font(
        stateLabel,
        UiTheme::titleFont(),
        0
    );
    lv_obj_set_style_text_color(stateLabel, UiTheme::text(), 0);
    lv_obj_align(stateLabel, LV_ALIGN_TOP_MID, 0, DISPLAY_CLASS_SMALL ? 2 : 9);

    progressBar = lv_bar_create(stateCard);
    lv_obj_set_size(
        progressBar,
        cardWidth - (DISPLAY_CLASS_SMALL ? 14 : 32),
        DISPLAY_CLASS_SMALL ? 5 : 12
    );
    lv_obj_align(progressBar, LV_ALIGN_BOTTOM_MID, 0, DISPLAY_CLASS_SMALL ? -2 : -9);
    lv_bar_set_range(progressBar, 0, 100);
    lv_obj_set_style_bg_color(progressBar, UiTheme::track(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(progressBar, UiTheme::accent(), LV_PART_INDICATOR);
    lv_obj_set_style_radius(progressBar, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(progressBar, 0, LV_PART_INDICATOR);

    actionButton = UiTheme::createPanel(container, UiTheme::accent());
    lv_obj_set_pos(actionButton, margin, actionY);
    lv_obj_set_size(actionButton, cardWidth, actionHeight);
    UiTheme::styleButton(actionButton, false, true);
    lv_obj_add_flag(actionButton, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(actionButton, handleAction, LV_EVENT_PRESSED, nullptr);
    lv_obj_add_event_cb(actionButton, handleAction, LV_EVENT_RELEASED, nullptr);
    lv_obj_add_event_cb(actionButton, handleAction, LV_EVENT_PRESS_LOST, nullptr);

    actionLabel = lv_label_create(actionButton);
    lv_obj_set_style_text_font(actionLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(actionLabel, UiTheme::text(), 0);
    lv_obj_center(actionLabel);

    UiOutputTestSafetyView_hide();
}

void UiOutputTestSafetyView_setActivateCallback(
    UiOutputTestSafetyView_ActivateFn callback
) {
    activateCallback = callback;
}

void UiOutputTestSafetyView_show() {
    visible = true;
    UiTheme::setVisible(container, true);
}

void UiOutputTestSafetyView_hide() {
    visible = false;
    actionHeld = false;
    UiTheme::setVisible(container, false);
}

void UiOutputTestSafetyView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
    titleLabel = nullptr;
    modeLabel = nullptr;
    throttleCard = nullptr;
    throttleLabel = nullptr;
    throttleValueLabel = nullptr;
    throttleBar = nullptr;
    throttleCenterMark = nullptr;
    stateCard = nullptr;
    stateLabel = nullptr;
    progressBar = nullptr;
    actionButton = nullptr;
    actionLabel = nullptr;
    visible = false;
    actionHeld = false;
}

bool UiOutputTestSafetyView_isVisible() {
    return visible;
}

bool UiOutputTestSafetyView_isActionHeld() {
    return actionHeld;
}

void UiOutputTestSafetyView_update(
    const OutputTestSafetySnapshot &snapshot,
    int throttlePercent,
    bool throttleMapped
) {
    if (!visible || container == nullptr) return;

    lv_bar_set_value(throttleBar, throttlePercent, LV_ANIM_OFF);
    if (throttleMapped) {
        lv_label_set_text_fmt(throttleValueLabel, "%+d%%", throttlePercent);
    } else {
        lv_label_set_text(throttleValueLabel, "UNMAPPED");
    }

    const char *stateText = "READY";
    const char *actionText = "HOLD 1.5S TO ARM";
    lv_color_t stateColor = UiTheme::text();
    int progress = 0;

    if (!throttleMapped) {
        stateText = "MAP THROTTLE FIRST";
        actionText = "CHECK UNAVAILABLE";
        stateColor = UiTheme::warning();
    } else {
        switch (snapshot.state) {
            case OUTPUT_TEST_WAITING_FOR_NEUTRAL:
                stateText = "CENTER THROTTLE";
                actionText = "KEEP HOLDING";
                stateColor = UiTheme::warning();
                break;
            case OUTPUT_TEST_HOLDING_TO_ARM:
                stateText = "KEEP HOLDING";
                actionText = "VERIFYING INTERLOCK";
                stateColor = UiTheme::accentSoft();
                progress = snapshot.holdProgressPercent;
                break;
            case OUTPUT_TEST_ARMED:
                stateText = "INTERLOCK PASSED";
                actionText = "OUTPUT STILL DISABLED";
                stateColor = UiTheme::success();
                progress = 100;
                break;
            case OUTPUT_TEST_TIMED_OUT:
                stateText = "CHECK TIMED OUT";
                actionText = "HOLD TO RETEST";
                stateColor = UiTheme::warning();
                break;
            case OUTPUT_TEST_DISARMED:
            default:
                if (!snapshot.throttleNeutral) {
                    stateText = "THROTTLE NOT NEUTRAL";
                    stateColor = UiTheme::warning();
                }
                break;
        }
    }

    lv_label_set_text(stateLabel, stateText);
    lv_obj_set_style_text_color(stateLabel, stateColor, 0);
    lv_label_set_text(actionLabel, actionText);
    lv_bar_set_value(progressBar, progress, LV_ANIM_OFF);

    const bool checkPassed = snapshot.state == OUTPUT_TEST_ARMED;
    lv_obj_set_style_bg_color(
        actionButton,
        checkPassed ? UiTheme::success() : UiTheme::accent(),
        0
    );
    lv_obj_set_style_text_color(
        actionLabel,
        checkPassed ? UiTheme::background() : UiTheme::text(),
        0
    );
}
