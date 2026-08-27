#include "FirmwareUpdateView.h"

#include <stdio.h>
#include <stdint.h>

#include "DisplayConfig.h"
#include "FirmwareInfo.h"
#if SOURCETX_RECOVERY_UPDATER
#include "UiModelRenameView.h"
#else
#include "UiManager.h"
#endif
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_12);

namespace {

constexpr uint8_t MAX_NETWORK_BUTTONS = 12;
constexpr uint8_t PRIMARY_BUTTON = MAX_NETWORK_BUTTONS;
constexpr uint8_t SECONDARY_BUTTON = PRIMARY_BUTTON + 1;
constexpr uint8_t RESCAN_BUTTON = SECONDARY_BUTTON + 1;
constexpr uint8_t BUTTON_COUNT = RESCAN_BUTTON + 1;

lv_obj_t *container = nullptr;
lv_obj_t *headingLabel = nullptr;
lv_obj_t *detailLabel = nullptr;
lv_obj_t *card = nullptr;
lv_obj_t *currentLabel = nullptr;
lv_obj_t *availableLabel = nullptr;
lv_obj_t *networkViewport = nullptr;
lv_obj_t *buttons[BUTTON_COUNT] = {nullptr};
lv_obj_t *buttonLabels[BUTTON_COUNT] = {nullptr};
lv_obj_t *networkInfoLabels[MAX_NETWORK_BUTTONS] = {nullptr};
int buttonActions[BUTTON_COUNT] = {0};
bool buttonPrimary[BUTTON_COUNT] = {false};
bool buttonDanger[BUTTON_COUNT] = {false};
int pressedButton = -1;
FirmwareUpdateView_ActivateFn activateCallback = nullptr;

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

void styleAction(uint8_t index, bool pressed, bool selected = false) {
    if (index >= BUTTON_COUNT || buttons[index] == nullptr) return;
    UiTheme::styleButton(
        buttons[index],
        pressed || selected,
        buttonPrimary[index]
    );
    if (buttonDanger[index]) {
        lv_obj_set_style_bg_color(buttons[index], UiTheme::danger(), 0);
        lv_obj_set_style_border_color(buttons[index], UiTheme::danger(), 0);
        lv_obj_set_style_text_color(buttonLabels[index], lv_color_white(), 0);
    } else {
        lv_obj_set_style_text_color(buttonLabels[index], UiTheme::text(), 0);
    }
    if (index < MAX_NETWORK_BUTTONS && networkInfoLabels[index] != nullptr) {
        lv_obj_set_style_text_color(
            networkInfoLabels[index],
            pressed || selected ? UiTheme::text() : UiTheme::muted(),
            0
        );
    }
}

void handleButton(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST) return;
    const uint8_t index = (uint8_t)(uintptr_t)lv_event_get_user_data(event);
    if (index >= BUTTON_COUNT) return;
    if (code == LV_EVENT_PRESSED) {
        pressedButton = index;
        styleAction(index, true);
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        styleAction(index, false);
        pressedButton = -1;
        return;
    }
    const bool activate = pressedButton == index &&
        releaseInside(event, buttons[index]);
    styleAction(index, false);
    pressedButton = -1;
    if (activate && activateCallback != nullptr) {
        activateCallback(buttonActions[index]);
    }
}

lv_obj_t *makeButton(lv_obj_t *parent, uint8_t index) {
    lv_obj_t *button = UiTheme::createPanel(parent, UiTheme::button());
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        button,
        handleButton,
        LV_EVENT_ALL,
        reinterpret_cast<void *>((uintptr_t)index)
    );
    buttonLabels[index] = lv_label_create(button);
    lv_obj_set_style_text_font(buttonLabels[index], UiTheme::bodyFont(), 0);
    lv_obj_set_width(buttonLabels[index], LV_PCT(92));
    lv_obj_set_style_text_align(buttonLabels[index], LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(buttonLabels[index], LV_LABEL_LONG_MODE_DOTS);
    lv_obj_center(buttonLabels[index]);
    return button;
}

void configureButton(
    uint8_t index,
    const char *text,
    int action,
    bool visible,
    bool primary = false,
    bool danger = false,
    bool selected = false
) {
    if (index >= BUTTON_COUNT) return;
    buttonActions[index] = action;
    buttonPrimary[index] = primary;
    buttonDanger[index] = danger;
    lv_label_set_text(buttonLabels[index], text != nullptr ? text : "");
    UiTheme::setVisible(buttons[index], visible);
    if (visible) styleAction(index, false, selected);
}

void hideAllButtons() {
    pressedButton = -1;
    for (uint8_t index = 0; index < BUTTON_COUNT; index++) {
        configureButton(index, "", 0, false);
        if (index < MAX_NETWORK_BUTTONS &&
            networkInfoLabels[index] != nullptr) {
            lv_label_set_text(networkInfoLabels[index], "");
        }
    }
}

const char *signalName(int32_t rssi) {
    if (rssi >= -55) return "EXCELLENT";
    if (rssi >= -67) return "GOOD";
    if (rssi >= -75) return "FAIR";
    return "WEAK";
}

void showCentered(
    const char *heading,
    const char *detail,
    const char *current,
    const char *available
) {
    UiTheme::setVisible(networkViewport, false);
    UiTheme::setVisible(card, true);
    lv_label_set_text(headingLabel, heading != nullptr ? heading : "");
    lv_label_set_text(detailLabel, detail != nullptr ? detail : "");
    lv_label_set_text(currentLabel, current != nullptr ? current : "");
    lv_label_set_text(availableLabel, available != nullptr ? available : "");
    UiTheme::setVisible(currentLabel, current != nullptr && current[0] != '\0');
    UiTheme::setVisible(
        availableLabel,
        available != nullptr && available[0] != '\0'
    );
    const bool currentVisible = current != nullptr && current[0] != '\0';
    const bool availableVisible = available != nullptr && available[0] != '\0';
    if (currentVisible) {
        lv_obj_align(
            currentLabel,
            LV_ALIGN_CENTER,
            availableVisible ? (DisplayConfig_isPortrait() ? -60 : -78) : 0,
            11
        );
    }
    if (availableVisible) {
        lv_obj_align(
            availableLabel,
            LV_ALIGN_CENTER,
            currentVisible ? (DisplayConfig_isPortrait() ? 60 : 78) : 0,
            11
        );
    }
}

}  // namespace

void FirmwareUpdateView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;
    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DisplayConfig_width(),
        DisplayConfig_height() - UI_CONTENT_Y);

    const bool portrait = DisplayConfig_isPortrait();
    const int cardX = portrait ? 16 : 64;
    const int cardY = portrait ? 24 : 28;
    const int cardWidth = portrait ? DisplayConfig_width() - 32 : 352;
    const int cardHeight = portrait ? 290 : 196;
    card = UiTheme::createPanel(container, UiTheme::surface());
    lv_obj_set_pos(card, cardX, cardY);
    lv_obj_set_size(card, cardWidth, cardHeight);
    UiTheme::styleCard(card, false);

    headingLabel = lv_label_create(card);
    lv_obj_set_style_text_font(headingLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(headingLabel, UiTheme::text(), 0);
    lv_obj_set_width(headingLabel, cardWidth - 32);
    lv_obj_set_style_text_align(headingLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(headingLabel, LV_ALIGN_TOP_MID, 0, 22);

    detailLabel = lv_label_create(card);
    lv_obj_set_style_text_font(detailLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(detailLabel, UiTheme::muted(), 0);
    lv_obj_set_width(detailLabel, cardWidth - 42);
    lv_obj_set_style_text_align(detailLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(detailLabel, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_align(detailLabel, LV_ALIGN_TOP_MID, 0, 58);

    currentLabel = lv_label_create(card);
    lv_obj_set_style_text_font(currentLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(currentLabel, UiTheme::muted(), 0);
    lv_obj_align(currentLabel, LV_ALIGN_CENTER, -78, 11);

    availableLabel = lv_label_create(card);
    lv_obj_set_style_text_font(availableLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(availableLabel, UiTheme::success(), 0);
    lv_obj_align(availableLabel, LV_ALIGN_CENTER, 78, 11);

    networkViewport = UiTheme::createPanel(container, UiTheme::surface());
    // Match the scanning/status card instead of expanding across the screen
    // when results arrive. Additional networks stay inside this viewport.
    lv_obj_set_pos(networkViewport, cardX, cardY);
    lv_obj_set_size(networkViewport, cardWidth, cardHeight);
    UiTheme::styleCard(networkViewport, false);
    lv_obj_add_flag(networkViewport, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(networkViewport, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(networkViewport, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_pad_all(networkViewport, 0, 0);

    for (uint8_t index = 0; index < MAX_NETWORK_BUTTONS; index++) {
        buttons[index] = makeButton(networkViewport, index);
        lv_obj_set_pos(buttons[index], 0, index * 38);
        lv_obj_set_size(buttons[index], cardWidth - 2, 38);
        lv_obj_set_style_radius(buttons[index], 0, 0);
        lv_obj_set_style_border_side(buttons[index], LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(buttons[index], 1, 0);

        // SSIDs can be long. Roll only the SSID gently back and forth while
        // signal/security information remains fixed and readable.
        lv_obj_set_width(buttonLabels[index], portrait ? 132 : 205);
        lv_obj_set_style_text_align(
            buttonLabels[index], LV_TEXT_ALIGN_LEFT, 0
        );
        lv_label_set_long_mode(
            buttonLabels[index], LV_LABEL_LONG_MODE_SCROLL
        );
        lv_obj_set_style_anim_duration(buttonLabels[index], 2200, 0);
        lv_obj_align(buttonLabels[index], LV_ALIGN_LEFT_MID, 12, 0);

        networkInfoLabels[index] = lv_label_create(buttons[index]);
        lv_obj_set_style_text_font(
            networkInfoLabels[index], &lv_font_montserrat_12, 0
        );
        lv_obj_set_style_text_color(
            networkInfoLabels[index], UiTheme::muted(), 0
        );
        lv_obj_set_width(networkInfoLabels[index], 116);
        lv_obj_set_style_text_align(
            networkInfoLabels[index], LV_TEXT_ALIGN_RIGHT, 0
        );
        lv_label_set_long_mode(
            networkInfoLabels[index], LV_LABEL_LONG_MODE_CLIP
        );
        lv_obj_align(networkInfoLabels[index], LV_ALIGN_RIGHT_MID, -12, 0);
    }

    buttons[PRIMARY_BUTTON] = makeButton(card, PRIMARY_BUTTON);
    lv_obj_set_size(buttons[PRIMARY_BUTTON], portrait ? 224 : 220, 46);
    lv_obj_align(buttons[PRIMARY_BUTTON], LV_ALIGN_BOTTOM_MID, 0, -18);

    buttons[SECONDARY_BUTTON] = makeButton(container, SECONDARY_BUTTON);
    lv_obj_set_pos(buttons[SECONDARY_BUTTON], portrait ? 168 : 316,
        portrait ? 332 : 238);
    lv_obj_set_size(buttons[SECONDARY_BUTTON], portrait ? 136 : 152, 38);

    buttons[RESCAN_BUTTON] = makeButton(container, RESCAN_BUTTON);
    lv_obj_set_pos(buttons[RESCAN_BUTTON], portrait ? 16 : 176,
        portrait ? 332 : 238);
    lv_obj_set_size(buttons[RESCAN_BUTTON], portrait ? 136 : 128, 38);

    FirmwareUpdateView_hide();
}

void FirmwareUpdateView_setActivateCallback(
    FirmwareUpdateView_ActivateFn callback
) {
    activateCallback = callback;
}

void FirmwareUpdateView_showFlow(
    const SourceTxUpdateSnapshot &snapshot,
    int selected
) {
    if (container == nullptr) return;
    hideAllButtons();
    UiTheme::setVisible(container, true);

    if (snapshot.state == SOURCE_UPDATE_NETWORKS_READY) {
        UiTheme::setVisible(card, false);
        UiTheme::setVisible(networkViewport, true);
        for (uint8_t index = 0; index < snapshot.networkCount &&
            index < MAX_NETWORK_BUTTONS; index++) {
            SourceTxWifiNetwork network;
            if (!SourceTxUpdater_network(index, network)) continue;
            char info[32];
            snprintf(
                info,
                sizeof(info),
                "%s  %s",
                signalName(network.rssi),
                network.secured ? "LOCK" : "OPEN"
            );
            configureButton(
                index,
                network.ssid,
                index,
                true,
                false,
                false,
                selected == index
            );
            lv_label_set_text(networkInfoLabels[index], info);
        }
        configureButton(
            RESCAN_BUTTON,
            "RESCAN",
            snapshot.networkCount,
            true,
            false,
            false,
            selected == snapshot.networkCount
        );
        return;
    }

    char current[36];
    char available[36];
    snprintf(current, sizeof(current), "CURRENT  v%s",
        snapshot.installedVersion);
    snprintf(available, sizeof(available), "NEW  v%s", snapshot.availableVersion);

    if (snapshot.state == SOURCE_UPDATE_CONNECTED) {
        showCentered("WI-FI CONNECTED", snapshot.ssid, "", "");
        configureButton(
            PRIMARY_BUTTON, "CHECK FOR UPDATES", 0, true, true,
            false, selected == 0
        );
        configureButton(
            SECONDARY_BUTTON, "CHANGE NETWORK", 1, true, false,
            false, selected == 1
        );
    } else if (snapshot.state == SOURCE_UPDATE_CURRENT) {
        showCentered("SOURCETX IS UP TO DATE", snapshot.message, current, "");
        configureButton(
            PRIMARY_BUTTON, "CHECK AGAIN", 0, true, true,
            false, selected == 0
        );
        configureButton(
            SECONDARY_BUTTON, "CHANGE NETWORK", 1, true, false,
            false, selected == 1
        );
    } else if (snapshot.state == SOURCE_UPDATE_AVAILABLE) {
        showCentered("NEW UPDATE AVAILABLE", "SIGNED RELEASE READY", current,
            available);
    } else if (snapshot.state == SOURCE_UPDATE_FAILED) {
        showCentered("UPDATE FAILED", snapshot.message, current, "");
        lv_obj_set_style_text_color(headingLabel, UiTheme::danger(), 0);
        configureButton(
            PRIMARY_BUTTON,
            snapshot.connected ? "RETRY" : "RESCAN",
            0,
            true,
            true,
            false,
            selected == 0
        );
        configureButton(
            SECONDARY_BUTTON,
            snapshot.connected ? "CHANGE NETWORK" : "EXIT UPDATE MODE",
            1,
            true,
            false,
            !snapshot.connected,
            selected == 1
        );
    } else if (snapshot.state == SOURCE_UPDATE_CONNECTING) {
        showCentered("CONNECTING TO WI-FI", snapshot.ssid, "", "");
    } else if (snapshot.state == SOURCE_UPDATE_CHECKING) {
        showCentered("CHECKING FOR UPDATES", snapshot.message, current, "");
    } else if (snapshot.state == SOURCE_UPDATE_DOWNLOADING) {
        showCentered("DOWNLOADING UPDATE", snapshot.message, current, available);
    } else if (snapshot.state == SOURCE_UPDATE_VERIFYING) {
        showCentered("VERIFYING UPDATE", snapshot.message, current, available);
    } else if (snapshot.state == SOURCE_UPDATE_SUCCESS) {
        showCentered("INSTALLATION SUCCESSFUL", snapshot.message, current,
            available);
    } else {
        showCentered("SCANNING FOR WI-FI", snapshot.message, "", "");
    }
    if (snapshot.state != SOURCE_UPDATE_FAILED) {
        lv_obj_set_style_text_color(headingLabel, UiTheme::text(), 0);
    }
}

void FirmwareUpdateView_showPassword(
    const char *ssid,
    const char *password,
    uint8_t cursor,
    bool revealPassword
) {
#if SOURCETX_RECOVERY_UPDATER
    UiModelRenameView_showText(
        ssid,
        "PASSWORD",
        password,
        cursor,
        63,
        true,
        revealPassword
    );
#else
    UiManager_showTextKeyboard(
        "CONNECT TO WI-FI",
        ssid,
        "PASSWORD",
        password,
        cursor,
        63,
        true,
        revealPassword
    );
#endif
}

void FirmwareUpdateView_hide() {
    pressedButton = -1;
    UiTheme::setVisible(container, false);
}

void FirmwareUpdateView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
    headingLabel = nullptr;
    detailLabel = nullptr;
    card = nullptr;
    currentLabel = nullptr;
    availableLabel = nullptr;
    networkViewport = nullptr;
    for (uint8_t index = 0; index < BUTTON_COUNT; index++) {
        buttons[index] = nullptr;
        buttonLabels[index] = nullptr;
        buttonActions[index] = 0;
        buttonPrimary[index] = false;
        buttonDanger[index] = false;
    }
    for (uint8_t index = 0; index < MAX_NETWORK_BUTTONS; index++) {
        networkInfoLabels[index] = nullptr;
    }
    pressedButton = -1;
}
