#include "UiCrsfCommandView.h"

#include "DisplayConfig.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_20);

namespace {

lv_obj_t *container = nullptr;
lv_obj_t *commandLabel = nullptr;
lv_obj_t *detailLabel = nullptr;
lv_obj_t *stateLabel = nullptr;
lv_obj_t *actionButton = nullptr;
lv_obj_t *actionLabel = nullptr;
lv_obj_t *progressBar = nullptr;
bool actionHeld = false;

void handleAction(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) actionHeld = true;
    else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        actionHeld = false;
    }
}

lv_obj_t *card(lv_obj_t *parent, int x, int y, int width, int height) {
    lv_obj_t *object = UiTheme::createPanel(parent, UiTheme::surface());
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, height);
    UiTheme::styleCard(object, false);
    return object;
}

}  // namespace

void UiCrsfCommandView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;
    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DISPLAY_WIDTH, UI_CONTENT_HEIGHT);

    const int margin = UiTheme::screenMargin();
    const int width = DISPLAY_WIDTH - margin * 2;
    lv_obj_t *mode = lv_label_create(container);
    lv_obj_set_style_text_font(mode, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(mode, UiTheme::warning(), 0);
    lv_obj_align(mode, LV_ALIGN_TOP_RIGHT, -margin, DISPLAY_CLASS_SMALL ? 1 : 10);
    lv_label_set_text(mode, "GUARDED");

    lv_obj_t *commandCard = card(
        container, margin, DISPLAY_CLASS_SMALL ? 15 : 42,
        width, DISPLAY_CLASS_SMALL ? 31 : 72
    );
    commandLabel = lv_label_create(commandCard);
    lv_obj_set_style_text_font(commandLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(commandLabel, UiTheme::text(), 0);
    lv_obj_set_width(commandLabel, width - 12);
    lv_label_set_long_mode(commandLabel, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(commandLabel, LV_ALIGN_TOP_LEFT, 6, 3);

    detailLabel = lv_label_create(commandCard);
    lv_obj_set_style_text_font(detailLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(detailLabel, UiTheme::muted(), 0);
    lv_obj_set_width(detailLabel, width - 12);
    lv_label_set_long_mode(detailLabel, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(detailLabel, LV_ALIGN_BOTTOM_LEFT, 6, -3);

    lv_obj_t *stateCard = card(
        container, margin, DISPLAY_CLASS_SMALL ? 49 : 126,
        width, DISPLAY_CLASS_SMALL ? 19 : 52
    );
    stateLabel = lv_label_create(stateCard);
    lv_obj_set_style_text_font(
        stateLabel,
        UiTheme::titleFont(),
        0
    );
    lv_obj_set_style_text_color(stateLabel, UiTheme::text(), 0);
    lv_obj_center(stateLabel);

    actionButton = card(
        container,
        margin,
        DISPLAY_CLASS_SMALL ? 72 : UI_CONTENT_HEIGHT - 58,
        width,
        DISPLAY_CLASS_SMALL ? 17 : 46
    );
    lv_obj_add_flag(actionButton, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(actionButton, handleAction, LV_EVENT_PRESSED, nullptr);
    lv_obj_add_event_cb(actionButton, handleAction, LV_EVENT_RELEASED, nullptr);
    lv_obj_add_event_cb(actionButton, handleAction, LV_EVENT_PRESS_LOST, nullptr);

    progressBar = lv_bar_create(actionButton);
    lv_obj_set_size(progressBar, width - 8, DISPLAY_CLASS_SMALL ? 3 : 7);
    lv_obj_align(progressBar, LV_ALIGN_BOTTOM_MID, 0, -2);
    lv_bar_set_range(progressBar, 0, 100);
    lv_obj_set_style_bg_color(progressBar, UiTheme::track(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(progressBar, UiTheme::success(), LV_PART_INDICATOR);

    actionLabel = lv_label_create(actionButton);
    lv_obj_set_style_text_font(actionLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(actionLabel, UiTheme::text(), 0);
    lv_obj_align(actionLabel, LV_ALIGN_TOP_MID, 0, DISPLAY_CLASS_SMALL ? 1 : 8);
    UiCrsfCommandView_hide();
}

void UiCrsfCommandView_show(
    const char *commandName,
    const char *stateText,
    const char *detailText,
    const char *actionText,
    uint8_t holdProgress,
    bool danger
) {
    if (container == nullptr) return;
    lv_label_set_text(commandLabel, commandName == nullptr ? "COMMAND" : commandName);
    lv_label_set_text(detailLabel, detailText == nullptr ? "" : detailText);
    lv_label_set_text(stateLabel, stateText == nullptr ? "READY" : stateText);
    lv_label_set_text(actionLabel, actionText == nullptr ? "" : actionText);
    lv_bar_set_value(progressBar, holdProgress > 100 ? 100 : holdProgress, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(
        actionButton,
        danger ? UiTheme::danger() : UiTheme::accent(),
        0
    );
    lv_obj_set_style_border_color(
        actionButton,
        danger ? UiTheme::warning() : UiTheme::accentSoft(),
        0
    );
    UiTheme::setVisible(container, true);
}

void UiCrsfCommandView_hide() {
    actionHeld = false;
    UiTheme::setVisible(container, false);
}

bool UiCrsfCommandView_isActionHeld() {
    return actionHeld;
}
