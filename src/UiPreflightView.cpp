#include "UiPreflightView.h"

#include <stdio.h>

#include "DisplayConfig.h"
#include "Debug.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_20);

namespace {

lv_obj_t *container = nullptr;
lv_obj_t *modeLabel = nullptr;
lv_obj_t *valueLabels[4] = {nullptr};
lv_obj_t *actionButton = nullptr;
lv_obj_t *actionLabel = nullptr;
lv_obj_t *progressBar = nullptr;
UiPreflightView_ActivateFn activateCallback = nullptr;

void handleAction(lv_event_t *event) {
    if (
        lv_event_get_code(event) == LV_EVENT_CLICKED &&
        activateCallback != nullptr
    ) {
        activateCallback(UI_PREFLIGHT_ACTION_ENTER);
    }
}

void setRow(
    int row,
    const char *text,
    lv_color_t color
) {
    if (row < 0 || row >= 4 || valueLabels[row] == nullptr) return;
    lv_label_set_text(valueLabels[row], text);
    lv_obj_set_style_text_color(valueLabels[row], color, 0);
}

}  // namespace

void UiPreflightView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;
    DEBUG_PRINTF("[UI] Building preflight view, heap %lu\n",
        (unsigned long)ESP.getFreeHeap());
    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DisplayConfig_width(),
        DisplayConfig_contentHeight());

    const int margin = UiTheme::screenMargin();
    lv_obj_t *title = lv_label_create(container);
    lv_obj_set_style_text_font(
        title,
        UiTheme::titleFont(),
        0
    );
    lv_obj_set_style_text_color(title, UiTheme::text(), 0);
    lv_obj_set_pos(title, margin, DISPLAY_CLASS_SMALL ? 1 : 8);
    lv_label_set_text(title, "STARTUP CHECK");

    modeLabel = lv_label_create(container);
    lv_obj_set_style_text_font(modeLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(modeLabel, UiTheme::warning(), 0);
    lv_obj_align(
        modeLabel,
        LV_ALIGN_TOP_RIGHT,
        -margin,
        DISPLAY_CLASS_SMALL ? 1 : 12
    );

    static const char *names[4] = {
        "MODEL", "THROTTLE", "BATTERY", "STORAGE"
    };
    const int firstRowY = DISPLAY_CLASS_SMALL ? 17 : 36;
    const int rowStep = DISPLAY_CLASS_SMALL ? 12 : 34;
    for (int row = 0; row < 4; row++) {
        lv_obj_t *card = UiTheme::createPanel(container, UiTheme::surface());
        lv_obj_set_pos(card, margin, firstRowY + row * rowStep);
        lv_obj_set_size(
            card,
            DisplayConfig_width() - margin * 2,
            DISPLAY_CLASS_SMALL ? 11 : 28
        );
        UiTheme::styleCard(card, false);

        lv_obj_t *name = lv_label_create(card);
        lv_obj_set_style_text_font(name, UiTheme::bodyFont(), 0);
        lv_obj_set_style_text_color(name, UiTheme::muted(), 0);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, DISPLAY_CLASS_SMALL ? 4 : 12, 0);
        lv_label_set_text(name, names[row]);

        valueLabels[row] = lv_label_create(card);
        lv_obj_set_style_text_font(valueLabels[row], UiTheme::bodyFont(), 0);
        lv_obj_align(
            valueLabels[row],
            LV_ALIGN_RIGHT_MID,
            DISPLAY_CLASS_SMALL ? -4 : -12,
            0
        );
    }

    const int actionHeight = DISPLAY_CLASS_SMALL ? 17 : 48;
    actionButton = UiTheme::createPanel(container, UiTheme::surfaceSelected());
    lv_obj_set_pos(
        actionButton,
        margin,
        DisplayConfig_contentHeight() - actionHeight -
            (DISPLAY_CLASS_SMALL ? 2 : 12)
    );
    lv_obj_set_size(actionButton, DisplayConfig_width() - margin * 2,
        actionHeight);
    UiTheme::styleCard(actionButton, false);
    lv_obj_add_flag(actionButton, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(actionButton, handleAction, LV_EVENT_CLICKED, nullptr);

    actionLabel = lv_label_create(actionButton);
    lv_obj_set_style_text_font(actionLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(actionLabel, UiTheme::text(), 0);
    lv_obj_center(actionLabel);

    progressBar = lv_bar_create(actionButton);
    lv_obj_set_size(
        progressBar,
        DisplayConfig_width() - margin * 2 - 8,
        DISPLAY_CLASS_SMALL ? 2 : 5
    );
    lv_obj_align(progressBar, LV_ALIGN_BOTTOM_MID, 0, -1);
    lv_bar_set_range(progressBar, 0, 100);
    lv_obj_set_style_bg_color(progressBar, UiTheme::track(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(
        progressBar,
        UiTheme::success(),
        LV_PART_INDICATOR
    );

    UiPreflightView_hide();
    DEBUG_PRINTF("[UI] Preflight view ready, heap %lu\n",
        (unsigned long)ESP.getFreeHeap());
}

void UiPreflightView_setActivateCallback(UiPreflightView_ActivateFn callback) {
    activateCallback = callback;
}

void UiPreflightView_show() {
    UiTheme::setVisible(container, true);
}

void UiPreflightView_hide() {
    UiTheme::setVisible(container, false);
}

void UiPreflightView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
    modeLabel = nullptr;
    for (int row = 0; row < 4; row++) valueLabels[row] = nullptr;
    actionButton = nullptr;
    actionLabel = nullptr;
    progressBar = nullptr;
}

void UiPreflightView_update(const StartupPreflightSnapshot &snapshot) {
    if (container == nullptr) return;
    lv_label_set_text(modeLabel, "OUTPUT LOCKED");

    setRow(
        0,
        snapshot.modelReady
            ? (snapshot.throttleMapped ? "READY" : "READY / NO THROTTLE")
            : "INVALID ROUTE",
        snapshot.modelReady ? UiTheme::success() : UiTheme::danger()
    );

    char throttle[32];
    if (!snapshot.controlDataReady) {
        snprintf(throttle, sizeof(throttle), "INITIALIZING");
    } else if (!snapshot.throttleControlCentered) {
        snprintf(throttle, sizeof(throttle), "%+d%%  CENTER",
            snapshot.throttlePercent);
    } else if (!snapshot.throttleOutputSafe) {
        snprintf(throttle, sizeof(throttle), "OUTPUT %u%%  ADJUST MID",
            snapshot.throttleOutputOffsetPercent);
    } else {
        snprintf(throttle, sizeof(throttle), "%+d%%  SAFE",
            snapshot.throttlePercent);
    }
    setRow(
        1,
        throttle,
        snapshot.throttleSafe ? UiTheme::success() : UiTheme::warning()
    );

    char battery[24];
    if (snapshot.batteryNeedsConfiguration) {
        snprintf(battery, sizeof(battery), "SELECT 1S / 2S / 3S");
    } else if (snapshot.batteryUsbOnly) {
        snprintf(battery, sizeof(battery), "USB ONLY / NO PACK");
    } else if (snapshot.batteryPresent) {
        snprintf(battery, sizeof(battery), "%.1fV  %s",
            snapshot.batteryVoltage,
            snapshot.batteryLow ? "LOW" : "OK");
    } else {
        snprintf(battery, sizeof(battery), "NOT FOUND");
    }
    setRow(
        2,
        battery,
        snapshot.batteryNeedsConfiguration ? UiTheme::danger() :
            snapshot.batteryLow ? UiTheme::danger() :
            (snapshot.batteryPresent ? UiTheme::success() : UiTheme::warning())
    );
    setRow(
        3,
        snapshot.storageHealthy ? "CHECKSUM OK" : "OUTPUT LOCKED",
        snapshot.storageHealthy ? UiTheme::success() : UiTheme::danger()
    );

    lv_bar_set_value(
        progressBar,
        snapshot.stableProgressPercent,
        LV_ANIM_OFF
    );
    lv_label_set_text(
        actionLabel,
        snapshot.readyToEnter ? "ENTER RADIO" :
            (!snapshot.storageHealthy ? "STORAGE SERVICE REQUIRED" :
             (!snapshot.controlDataReady ? "WAITING FOR CONTROLS" :
              (!snapshot.throttleControlCentered ? "CENTER THROTTLE" :
              (!snapshot.throttleOutputSafe ? "SET THROTTLE MIDPOINT" :
               "CHECK SAFETY SWITCHES"))))
    );
    lv_obj_set_style_bg_color(
        actionButton,
        snapshot.readyToEnter ? UiTheme::success() : UiTheme::surfaceSelected(),
        0
    );
    lv_obj_set_style_text_color(
        actionLabel,
        snapshot.readyToEnter ? UiTheme::background() : UiTheme::text(),
        0
    );
}
