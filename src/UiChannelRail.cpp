#include "UiChannelRail.h"

#include <stdint.h>
#include <stdlib.h>

#include "UiTheme.h"

namespace {

constexpr int ROW_HEIGHT = 30;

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

void ensureVisible(UiChannelRail &rail) {
    if (rail.viewport == nullptr) return;
    const int top = rail.selectedChannel * ROW_HEIGHT;
    const int bottom = top + ROW_HEIGHT;
    const int height = lv_obj_get_height(rail.viewport);
    int scrollY = lv_obj_get_scroll_y(rail.viewport);
    if (scrollY < 0) scrollY = 0;
    if (top < scrollY) {
        lv_obj_scroll_to_y(rail.viewport, top, LV_ANIM_OFF);
    } else if (bottom > scrollY + height) {
        lv_obj_scroll_to_y(rail.viewport, bottom - height, LV_ANIM_OFF);
    }
}

void refresh(UiChannelRail &rail) {
    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        if (rail.rows[channel] == nullptr) continue;
        const bool selected = channel == rail.selectedChannel;
        lv_obj_set_style_bg_color(
            rail.rows[channel],
            selected ? UiTheme::surfaceSelected() : UiTheme::surface(),
            0
        );
        lv_obj_set_style_text_color(
            rail.labels[channel],
            selected ? UiTheme::text() : UiTheme::muted(),
            0
        );
    }
    ensureVisible(rail);
}

void handleScroll(lv_event_t *event) {
    UiChannelRail *rail = static_cast<UiChannelRail *>(
        lv_event_get_user_data(event));
    if (rail != nullptr && rail->interact != nullptr) rail->interact();
}

void handleChannel(lv_event_t *event) {
    lv_obj_t *row = lv_event_get_current_target_obj(event);
    UiChannelRail *rail = static_cast<UiChannelRail *>(
        lv_obj_get_user_data(row));
    if (rail == nullptr) return;
    const int channel = (int)(intptr_t)lv_event_get_user_data(event);
    if (channel < 0 || channel >= CRSF_CHANNEL_COUNT) return;

    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        if (rail->interact != nullptr) rail->interact();
        lv_indev_t *indev = lv_event_get_indev(event);
        if (indev != nullptr) lv_indev_get_point(indev, &rail->touchStart);
        rail->touchMoved = false;
        rail->pressChanged =
            channel != rail->selectedChannel || !rail->focused;
        if (rail->pressChanged) {
            rail->selectedChannel = channel;
            rail->focused = true;
            refresh(*rail);
            if (rail->focus != nullptr) rail->focus(rail->actionBase + channel);
        }
        return;
    }
    if (code == LV_EVENT_PRESSING) {
        lv_indev_t *indev = lv_event_get_indev(event);
        if (indev == nullptr) return;
        lv_point_t point;
        lv_indev_get_point(indev, &point);
        if (abs((int)point.x - (int)rail->touchStart.x) >= 7 ||
            abs((int)point.y - (int)rail->touchStart.y) >= 7) {
            rail->touchMoved = true;
        }
        return;
    }
    if (code == LV_EVENT_RELEASED) {
        if ((rail->pressChanged || rail->activateUnchanged) &&
            !rail->touchMoved && releaseInside(event, row) &&
            rail->activate != nullptr) {
            rail->activate(rail->actionBase + channel);
        }
    }
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        rail->pressChanged = false;
        rail->touchMoved = false;
    }
}

}  // namespace

void UiChannelRail_begin(
    UiChannelRail &rail,
    lv_obj_t *parent,
    int x,
    int titleY,
    int viewportY,
    int width,
    int height,
    int actionBase,
    bool activateUnchanged,
    UiChannelRailActionFn activate,
    UiChannelRailActionFn focus,
    UiChannelRailInteractionFn interact
) {
    if (parent == nullptr || rail.viewport != nullptr) return;
    rail.actionBase = actionBase;
    rail.activateUnchanged = activateUnchanged;
    rail.activate = activate;
    rail.focus = focus;
    rail.interact = nullptr;

    lv_obj_t *title = lv_label_create(parent);
    lv_obj_set_style_text_font(title, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(title, UiTheme::muted(), 0);
    lv_obj_set_width(title, width);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(title, "CHANNELS");
    lv_obj_set_pos(title, x, titleY);

    rail.viewport = UiTheme::createPanel(parent, UiTheme::surface());
    lv_obj_set_pos(rail.viewport, x, viewportY);
    lv_obj_set_size(rail.viewport, width, height);
    UiTheme::styleCard(rail.viewport, false);
    lv_obj_set_style_clip_corner(rail.viewport, true, 0);
    lv_obj_add_flag(rail.viewport, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(rail.viewport, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    lv_obj_clear_flag(rail.viewport, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(rail.viewport, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(rail.viewport, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_event_cb(
        rail.viewport, handleScroll, LV_EVENT_SCROLL, &rail);

    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        rail.rows[channel] = UiTheme::createPanel(
            rail.viewport, UiTheme::surface());
        lv_obj_set_user_data(rail.rows[channel], &rail);
        lv_obj_set_pos(rail.rows[channel], 1, channel * ROW_HEIGHT);
        lv_obj_set_size(rail.rows[channel], width - 2, ROW_HEIGHT);
        lv_obj_set_style_radius(rail.rows[channel], 0, 0);
        lv_obj_set_style_border_color(
            rail.rows[channel], UiTheme::border(), 0);
        lv_obj_set_style_border_side(
            rail.rows[channel], LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(
            rail.rows[channel],
            channel + 1 < CRSF_CHANNEL_COUNT ? 1 : 0,
            0
        );
        lv_obj_add_flag(rail.rows[channel], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            rail.rows[channel],
            handleChannel,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)channel)
        );

        rail.labels[channel] = lv_label_create(rail.rows[channel]);
        lv_obj_set_style_text_font(
            rail.labels[channel], UiTheme::bodyFont(), 0);
        lv_label_set_text_fmt(rail.labels[channel], "CH%02d", channel + 1);
        lv_obj_align(rail.labels[channel], LV_ALIGN_LEFT_MID, 12, 0);
    }
    refresh(rail);
    rail.interact = interact;
}

void UiChannelRail_setSelection(
    UiChannelRail &rail,
    int channel,
    bool focused
) {
    rail.selectedChannel = constrain(channel, 0, CRSF_CHANNEL_COUNT - 1);
    rail.focused = focused;
    refresh(rail);
}

void UiChannelRail_resetScroll(UiChannelRail &rail) {
    if (rail.viewport != nullptr) {
        lv_obj_scroll_to_y(rail.viewport, 0, LV_ANIM_OFF);
    }
    rail.pressChanged = false;
    rail.touchMoved = false;
}

void UiChannelRail_release(UiChannelRail &rail) {
    rail.activate = nullptr;
    rail.focus = nullptr;
    rail.interact = nullptr;
    rail.viewport = nullptr;
    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        rail.rows[channel] = nullptr;
        rail.labels[channel] = nullptr;
    }
    rail.pressChanged = false;
    rail.touchMoved = false;
}
