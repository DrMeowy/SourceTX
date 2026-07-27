#include "UiInputMonitorView.h"

#include "DisplayConfig.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_20);

static constexpr int CONTROL_COUNT = 2;

static lv_obj_t *container = nullptr;
static lv_obj_t *statusLabel = nullptr;
static lv_obj_t *cards[CONTROL_COUNT];
static lv_obj_t *nameLabels[CONTROL_COUNT];
static lv_obj_t *valueLabels[CONTROL_COUNT];
static lv_obj_t *bars[CONTROL_COUNT];
static lv_obj_t *detailLabels[CONTROL_COUNT];
static lv_obj_t *validationLabel = nullptr;
static bool visible = false;

static void styleBar(lv_obj_t *bar, lv_color_t indicatorColor) {
    lv_bar_set_range(bar, -1000, 1000);
    lv_bar_set_mode(bar, LV_BAR_MODE_SYMMETRICAL);
    lv_obj_set_style_bg_color(bar, UiTheme::track(), LV_PART_MAIN);
    lv_obj_set_style_border_width(bar, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(bar, UiTheme::border(), LV_PART_MAIN);
    lv_obj_set_style_pad_all(bar, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, indicatorColor, LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar, 0, LV_PART_INDICATOR);
}

void UiInputMonitorView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DISPLAY_WIDTH, UI_CONTENT_HEIGHT);

    const int margin = UiTheme::screenMargin();
    const int rowsY = DISPLAY_CLASS_SMALL ? 15 : 34;
    const int gap = UiTheme::cardGap();
    const int bottomSpace = DISPLAY_CLASS_SMALL ? 3 : 58;
    const int cardWidth = DISPLAY_WIDTH - margin * 2;
    const int cardHeight =
        (UI_CONTENT_HEIGHT - rowsY - bottomSpace - gap) / CONTROL_COUNT;

    statusLabel = lv_label_create(container);
    lv_obj_set_style_text_font(statusLabel, UiTheme::bodyFont(), 0);
    lv_obj_align(
        statusLabel,
        LV_ALIGN_TOP_RIGHT,
        -margin,
        DISPLAY_CLASS_SMALL ? 1 : 10
    );

    for (int control = 0; control < CONTROL_COUNT; control++) {
        const lv_color_t controlColor =
            control == 0 ? UiTheme::success() : UiTheme::coral();

        cards[control] = UiTheme::createPanel(container, UiTheme::surface());
        lv_obj_set_pos(
            cards[control],
            margin,
            rowsY + control * (cardHeight + gap)
        );
        lv_obj_set_size(cards[control], cardWidth, cardHeight);
        UiTheme::styleCard(cards[control], false);

        nameLabels[control] = lv_label_create(cards[control]);
        lv_obj_set_style_text_font(
            nameLabels[control],
            UiTheme::titleFont(),
            0
        );
        lv_obj_set_style_text_color(nameLabels[control], controlColor, 0);
        lv_obj_set_pos(nameLabels[control], DISPLAY_CLASS_SMALL ? 6 : 16, 2);

        valueLabels[control] = lv_label_create(cards[control]);
        lv_obj_set_style_text_font(
            valueLabels[control],
            UiTheme::titleFont(),
            0
        );
        lv_obj_set_style_text_color(valueLabels[control], UiTheme::text(), 0);
        lv_obj_align(
            valueLabels[control],
            LV_ALIGN_TOP_RIGHT,
            DISPLAY_CLASS_SMALL ? -6 : -16,
            2
        );

        bars[control] = lv_bar_create(cards[control]);
        lv_obj_set_pos(
            bars[control],
            DISPLAY_CLASS_SMALL ? 7 : 16,
            DISPLAY_CLASS_SMALL ? 14 : 30
        );
        lv_obj_set_size(
            bars[control],
            cardWidth - (DISPLAY_CLASS_SMALL ? 14 : 32),
            DISPLAY_CLASS_SMALL ? 6 : 15
        );
        styleBar(bars[control], controlColor);

        detailLabels[control] = lv_label_create(cards[control]);
        lv_obj_set_style_text_font(detailLabels[control], UiTheme::bodyFont(), 0);
        lv_obj_set_style_text_color(detailLabels[control], UiTheme::muted(), 0);
        lv_obj_set_width(detailLabels[control], cardWidth - 12);
        lv_obj_set_style_text_align(detailLabels[control], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(
            detailLabels[control],
            LV_ALIGN_BOTTOM_MID,
            0,
            DISPLAY_CLASS_SMALL ? -1 : -4
        );
    }

    if (!DISPLAY_CLASS_SMALL) {
        validationLabel = lv_label_create(container);
        lv_obj_set_style_text_font(validationLabel, UiTheme::bodyFont(), 0);
        lv_obj_set_style_text_color(validationLabel, UiTheme::muted(), 0);
        lv_obj_set_width(validationLabel, DISPLAY_WIDTH - margin * 2);
        lv_obj_set_style_text_align(validationLabel, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(validationLabel, LV_ALIGN_BOTTOM_MID, 0, -16);
    }

    UiInputMonitorView_hide();
}

void UiInputMonitorView_show() {
    visible = true;
    UiTheme::setVisible(container, true);
}

void UiInputMonitorView_hide() {
    visible = false;
    UiTheme::setVisible(container, false);
}

bool UiInputMonitorView_isVisible() {
    return visible;
}

void UiInputMonitorView_update(const ControlRouteSnapshot &snapshot) {
    if (!visible || container == nullptr) return;

    const int channels[CONTROL_COUNT] = {
        snapshot.validation.steeringOutputChannel,
        snapshot.validation.throttleOutputChannel
    };
    const int rawValues[CONTROL_COUNT] = {
        snapshot.logicalSteeringRaw,
        snapshot.logicalThrottleRaw
    };
    const int calibrated[CONTROL_COUNT] = {
        snapshot.steeringCalibratedPercent,
        snapshot.throttleCalibratedPercent
    };
    const int finalValues[CONTROL_COUNT] = {
        snapshot.steeringFinalPercent,
        snapshot.throttleFinalPercent
    };
    const char *names[CONTROL_COUNT] = {"STEERING", "THROTTLE"};
    const int inputSlots[CONTROL_COUNT] = {
        snapshot.steeringInputSlot,
        snapshot.throttleInputSlot
    };
    const int gpios[CONTROL_COUNT] = {
        snapshot.steeringGpio,
        snapshot.throttleGpio
    };

    for (int control = 0; control < CONTROL_COUNT; control++) {
        if (channels[control] >= 0) {
            lv_label_set_text_fmt(
                nameLabels[control],
                "%s  CH%02d",
                names[control],
                channels[control] + 1
            );
            lv_label_set_text_fmt(
                valueLabels[control],
                "%+d%%",
                finalValues[control]
            );
        } else {
            lv_label_set_text_fmt(nameLabels[control], "%s  CH--", names[control]);
            lv_label_set_text(valueLabels[control], "UNMAPPED");
        }

        lv_bar_set_value(bars[control], calibrated[control] * 10, LV_ANIM_OFF);
        if (inputSlots[control] < 0) {
            lv_label_set_text(detailLabels[control], "NO INPUT SLOT");
        } else if (DISPLAY_CLASS_SMALL) {
            lv_label_set_text_fmt(
                detailLabels[control],
                "A%d G%d R%d C%+d O%+d",
                inputSlots[control] + 1,
                gpios[control],
                rawValues[control],
                calibrated[control],
                finalValues[control]
            );
        } else {
            lv_label_set_text_fmt(
                detailLabels[control],
                "AUX%d GPIO%d  RAW %d  |  CAL %+d%%  |  OUT %+d%%",
                inputSlots[control] + 1,
                gpios[control],
                rawValues[control],
                calibrated[control],
                finalValues[control]
            );
        }
    }

    const uint16_t issues = snapshot.validation.issues;
    const uint16_t blockingIssues =
        CONTROL_ROUTE_STEERING_MISSING |
        CONTROL_ROUTE_THROTTLE_MISSING |
        CONTROL_ROUTE_CALIBRATION_INVALID |
        CONTROL_ROUTE_ENDPOINTS_INVALID |
        CONTROL_ROUTE_SOURCE_INVALID;
    const uint16_t multipleIssues =
        CONTROL_ROUTE_STEERING_DUPLICATE |
        CONTROL_ROUTE_THROTTLE_DUPLICATE;
    if ((issues & blockingIssues) != 0) {
        lv_label_set_text(statusLabel, "MAP ERROR");
        lv_obj_set_style_text_color(statusLabel, UiTheme::danger(), 0);
    } else if ((issues & multipleIssues) != 0) {
        lv_label_set_text(statusLabel, "MULTI");
        lv_obj_set_style_text_color(statusLabel, UiTheme::warning(), 0);
    } else {
        lv_label_set_text(statusLabel, "ROUTE OK");
        lv_obj_set_style_text_color(statusLabel, UiTheme::success(), 0);
    }

    if (validationLabel != nullptr) {
        lv_label_set_text_fmt(
            validationLabel,
            "STEERING MAPS %u  |  THROTTLE MAPS %u  |  BAD SOURCES %u  |  ISSUES 0x%02X",
            snapshot.validation.steeringAssignments,
            snapshot.validation.throttleAssignments,
            snapshot.validation.invalidSourceAssignments,
            issues
        );
        lv_obj_set_style_text_color(
            validationLabel,
            issues == CONTROL_ROUTE_ISSUE_NONE
                ? UiTheme::muted()
                : UiTheme::danger(),
            0
        );
    }
}
