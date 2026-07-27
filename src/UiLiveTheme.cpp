#include "UiLiveTheme.h"

#include "DisplayConfig.h"
#include "UiTheme.h"
#include "UiDashboardView.h"

namespace {

enum PaletteSlot : uint8_t {
    PALETTE_BACKGROUND = 0,
    PALETTE_BACKGROUND_BOTTOM,
    PALETTE_HEADER,
    PALETTE_SURFACE,
    PALETTE_SURFACE_SELECTED,
    PALETTE_BUTTON,
    PALETTE_ACCENT,
    PALETTE_ACCENT_SOFT,
    PALETTE_BORDER,
    PALETTE_TRACK,
    PALETTE_SUCCESS,
    PALETTE_WARNING,
    PALETTE_DANGER,
    PALETTE_CORAL,
    PALETTE_MUTED,
    PALETTE_TEXT,
    PALETTE_COUNT
};

struct PaletteSnapshot {
    lv_color_t colors[PALETTE_COUNT];
};

lv_obj_t *targetScreen = nullptr;
lv_obj_t *overlay = nullptr;
lv_obj_t *statusLabel = nullptr;
lv_timer_t *applyTimer = nullptr;
UiThemeMode pendingMode = UI_THEME_DARK;
UiAccentColor pendingAccent = UI_ACCENT_BLUE;
uint8_t phase = 0;

PaletteSnapshot capturePalette() {
    PaletteSnapshot snapshot;
    snapshot.colors[PALETTE_BACKGROUND] = UiTheme::background();
    snapshot.colors[PALETTE_BACKGROUND_BOTTOM] = UiTheme::backgroundBottom();
    snapshot.colors[PALETTE_HEADER] = UiTheme::header();
    snapshot.colors[PALETTE_SURFACE] = UiTheme::surface();
    snapshot.colors[PALETTE_SURFACE_SELECTED] = UiTheme::surfaceSelected();
    snapshot.colors[PALETTE_BUTTON] = UiTheme::button();
    snapshot.colors[PALETTE_ACCENT] = UiTheme::accent();
    snapshot.colors[PALETTE_ACCENT_SOFT] = UiTheme::accentSoft();
    snapshot.colors[PALETTE_BORDER] = UiTheme::border();
    snapshot.colors[PALETTE_TRACK] = UiTheme::track();
    snapshot.colors[PALETTE_SUCCESS] = UiTheme::success();
    snapshot.colors[PALETTE_WARNING] = UiTheme::warning();
    snapshot.colors[PALETTE_DANGER] = UiTheme::danger();
    snapshot.colors[PALETTE_CORAL] = UiTheme::coral();
    snapshot.colors[PALETTE_MUTED] = UiTheme::muted();
    snapshot.colors[PALETTE_TEXT] = UiTheme::text();
    return snapshot;
}

bool remapColor(
    lv_color_t source,
    const PaletteSnapshot &before,
    const PaletteSnapshot &after,
    lv_color_t &result
) {
    for (uint8_t index = 0; index < PALETTE_COUNT; index++) {
        if (lv_color_eq(source, before.colors[index])) {
            result = after.colors[index];
            return true;
        }
    }
    return false;
}

void remapProperty(
    lv_obj_t *object,
    lv_style_prop_t property,
    lv_style_selector_t selector,
    const PaletteSnapshot &before,
    const PaletteSnapshot &after
) {
    lv_style_value_t value;
    if (
        lv_obj_get_local_style_prop(object, property, &value, selector) !=
        LV_STYLE_RES_FOUND
    ) {
        return;
    }
    lv_color_t mapped;
    if (!remapColor(value.color, before, after, mapped)) return;
    value.color = mapped;
    lv_obj_set_local_style_prop(object, property, value, selector);
}

void remapTree(
    lv_obj_t *object,
    const PaletteSnapshot &before,
    const PaletteSnapshot &after
) {
    if (object == nullptr) return;
    static const lv_style_prop_t properties[] = {
        LV_STYLE_BG_COLOR,
        LV_STYLE_BG_GRAD_COLOR,
        LV_STYLE_BORDER_COLOR,
        LV_STYLE_TEXT_COLOR,
        LV_STYLE_LINE_COLOR,
        LV_STYLE_ARC_COLOR,
        LV_STYLE_IMAGE_RECOLOR,
        LV_STYLE_SHADOW_COLOR,
        LV_STYLE_OUTLINE_COLOR
    };
    static const lv_style_selector_t selectors[] = {
        0,
        LV_STATE_PRESSED,
        LV_STATE_FOCUSED,
        LV_PART_INDICATOR,
        LV_PART_ITEMS,
        (lv_style_selector_t)(
            (uint32_t)LV_PART_ITEMS | (uint32_t)LV_STATE_PRESSED
        ),
        LV_PART_SELECTED,
        (lv_style_selector_t)(
            (uint32_t)LV_PART_SELECTED | (uint32_t)LV_STATE_CHECKED
        ),
        (lv_style_selector_t)(
            (uint32_t)LV_PART_SELECTED | (uint32_t)LV_STATE_PRESSED
        )
    };

    for (lv_style_selector_t selector : selectors) {
        for (lv_style_prop_t property : properties) {
            remapProperty(object, property, selector, before, after);
        }
    }

    const uint32_t childCount = lv_obj_get_child_count(object);
    for (uint32_t index = 0; index < childCount; index++) {
        remapTree(lv_obj_get_child(object, index), before, after);
    }
}

void removeOverlay() {
    if (overlay != nullptr) {
        lv_obj_delete(overlay);
        overlay = nullptr;
        statusLabel = nullptr;
    }
}

void applyTimerCallback(lv_timer_t *timer) {
    if (phase == 0) {
        const PaletteSnapshot before = capturePalette();
        UiDashboardView_applyTheme(pendingMode, pendingAccent);
        UiTheme::configure(pendingMode, pendingAccent);
        const PaletteSnapshot after = capturePalette();

        lv_obj_enable_style_refresh(false);
        remapTree(targetScreen, before, after);
        remapTree(lv_layer_top(), before, after);
        lv_obj_enable_style_refresh(true);
        lv_obj_report_style_change(nullptr);
        if (targetScreen != nullptr) lv_obj_invalidate(targetScreen);
        lv_obj_invalidate(lv_layer_top());

        if (statusLabel != nullptr) lv_label_set_text(statusLabel, "THEME UPDATED");
        phase = 1;
        lv_timer_set_period(timer, 320);
        lv_timer_reset(timer);
        return;
    }

    removeOverlay();
    lv_timer_delete(timer);
    applyTimer = nullptr;
    phase = 0;
}

void showOverlay() {
    removeOverlay();
    overlay = lv_obj_create(lv_layer_top());
    lv_obj_set_pos(overlay, 0, 0);
    lv_obj_set_size(overlay, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    lv_obj_set_style_bg_color(overlay, UiTheme::background(), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_80, 0);
    lv_obj_set_style_border_width(overlay, 0, 0);
    lv_obj_set_style_radius(overlay, 0, 0);
    lv_obj_set_style_pad_all(overlay, 0, 0);
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *card = lv_obj_create(overlay);
    lv_obj_set_size(card, 290, 96);
    lv_obj_center(card);
    lv_obj_set_style_bg_color(card, UiTheme::surface(), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, UiTheme::accentSoft(), 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *spinner = lv_spinner_create(card);
    lv_obj_set_size(spinner, 30, 30);
    lv_obj_align(spinner, LV_ALIGN_LEFT_MID, 22, 0);
    lv_obj_set_style_arc_width(spinner, 4, LV_PART_MAIN);
    lv_obj_set_style_arc_color(spinner, UiTheme::track(), LV_PART_MAIN);
    lv_obj_set_style_arc_width(spinner, 4, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(spinner, UiTheme::accent(), LV_PART_INDICATOR);

    statusLabel = lv_label_create(card);
    lv_obj_set_style_text_font(statusLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(statusLabel, UiTheme::text(), 0);
    lv_label_set_text(statusLabel, "APPLYING THEME...");
    lv_obj_align(statusLabel, LV_ALIGN_LEFT_MID, 72, 0);
}

}  // namespace

void UiLiveTheme_apply(
    lv_obj_t *screen,
    UiThemeMode mode,
    UiAccentColor accent
) {
    targetScreen = screen;
    pendingMode = mode == UI_THEME_LIGHT ? UI_THEME_LIGHT : UI_THEME_DARK;
    pendingAccent = accent < UI_ACCENT_COUNT ? accent : UI_ACCENT_BLUE;
    showOverlay();

    if (applyTimer == nullptr) {
        phase = 0;
        applyTimer = lv_timer_create(applyTimerCallback, 70, nullptr);
    } else {
        phase = 0;
        lv_timer_set_period(applyTimer, 70);
        lv_timer_reset(applyTimer);
    }
}
