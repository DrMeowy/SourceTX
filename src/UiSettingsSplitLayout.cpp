#include "UiSettingsSplitLayout.h"

#include <string.h>

#include "UiTheme.h"
#include "UiStarIcon.h"

namespace UiSettingsSplitLayout {

lv_obj_t *drawerOverlay = nullptr;
lv_obj_t *drawerClip = nullptr;
lv_obj_t *drawerPanel = nullptr;
lv_obj_t *drawerRows[CATEGORY_CAPACITY] = {nullptr};
lv_obj_t *drawerLabels[CATEGORY_CAPACITY] = {nullptr};

lv_obj_t *workspace = nullptr;
lv_obj_t *workspaceTitle = nullptr;
lv_obj_t *workspaceViewport = nullptr;
lv_obj_t *workspaceSpacer = nullptr;
lv_obj_t *workspaceRows[ROW_POOL_SIZE] = {nullptr};
lv_obj_t *workspaceLabels[ROW_POOL_SIZE] = {nullptr};
lv_obj_t *workspaceStars[ROW_POOL_SIZE] = {nullptr};
lv_obj_t *workspaceChevrons[ROW_POOL_SIZE] = {nullptr};
lv_obj_t *workspaceCategoryRows[CATEGORY_CAPACITY] = {nullptr};
lv_obj_t *workspaceCategoryLabels[CATEGORY_CAPACITY] = {nullptr};

namespace {

void setPanelBase(lv_obj_t *object, lv_color_t color) {
    if (object == nullptr) return;
    lv_obj_set_style_bg_color(object, color, 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(object, 0, 0);
    lv_obj_set_style_radius(object, 0, 0);
    lv_obj_set_style_pad_all(object, 0, 0);
    lv_obj_clear_flag(object, LV_OBJ_FLAG_SCROLLABLE);
}

}  // namespace

void begin(
    lv_obj_t *parent,
    lv_event_cb_t shadeInput,
    lv_event_cb_t categoryInput,
    lv_event_cb_t itemInput
) {
    if (parent == nullptr || drawerOverlay != nullptr) return;

    drawerOverlay = lv_obj_create(parent);
    lv_obj_set_pos(drawerOverlay, 0, 0);
    lv_obj_set_size(drawerOverlay, DisplayConfig_width(),
        DisplayConfig_height());
    setPanelBase(drawerOverlay, UiTheme::background());
    lv_obj_set_style_bg_opa(drawerOverlay, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(drawerOverlay, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *drawerShade = lv_obj_create(drawerOverlay);
    // Keep the dashboard status bar while the quick-settings drawer is open. The drawer and its dismiss area
    // now begin at the same Y position as the full settings workspace, so the transition feels continuous.
    lv_obj_set_pos(drawerShade, 0, UI_CONTENT_Y);
    lv_obj_set_size(drawerShade, DisplayConfig_width(), WORKSPACE_HEIGHT);
    setPanelBase(drawerShade, lv_color_black());
    lv_obj_set_style_bg_opa(drawerShade, LV_OPA_50, 0);
    lv_obj_add_flag(drawerShade, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(drawerShade, shadeInput, LV_EVENT_ALL, nullptr);

    // Clip the top-down animation below the persistent status bar. Without a
    // viewport, the moving panel would briefly paint over the status bar.
    drawerClip = lv_obj_create(drawerOverlay);
    lv_obj_set_pos(drawerClip, DRAWER_X, UI_CONTENT_Y);
    lv_obj_set_size(drawerClip, RAIL_WIDTH, WORKSPACE_HEIGHT);
    setPanelBase(drawerClip, UiTheme::background());
    lv_obj_set_style_bg_opa(drawerClip, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(drawerClip, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(drawerClip, LV_OBJ_FLAG_OVERFLOW_VISIBLE);

    drawerPanel = lv_obj_create(drawerClip);
    lv_obj_set_pos(drawerPanel, 0, 0);
    lv_obj_set_size(drawerPanel, RAIL_WIDTH, WORKSPACE_HEIGHT);
    setPanelBase(drawerPanel, UiTheme::surface());
    lv_obj_set_style_border_color(drawerPanel, UiTheme::border(), 0);
    lv_obj_set_style_border_side(drawerPanel, LV_BORDER_SIDE_LEFT, 0);
    lv_obj_set_style_border_width(drawerPanel, 1, 0);

    lv_obj_t *drawerTitle = lv_label_create(drawerPanel);
    lv_obj_set_style_text_font(drawerTitle, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(drawerTitle, UiTheme::muted(), 0);
    lv_label_set_text(drawerTitle, "SETTINGS");
    lv_obj_align(drawerTitle, LV_ALIGN_TOP_LEFT, 12, 11);

    // Drawer and workspace rails share the same geometry.
    const int drawerRowTop = CATEGORY_TITLE_HEIGHT;
    const int drawerRowHeight =
        (WORKSPACE_HEIGHT - drawerRowTop) / CATEGORY_CAPACITY;
    for (int index = 0; index < CATEGORY_CAPACITY; index++) {
        drawerRows[index] = lv_obj_create(drawerPanel);
        lv_obj_set_pos(
            drawerRows[index],
            0,
            drawerRowTop + index * drawerRowHeight
        );
        lv_obj_set_size(drawerRows[index], RAIL_WIDTH, drawerRowHeight);
        setPanelBase(drawerRows[index], UiTheme::surface());
        lv_obj_add_flag(drawerRows[index], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            drawerRows[index],
            categoryInput,
            LV_EVENT_ALL,
            nullptr
        );

        drawerLabels[index] = lv_label_create(drawerRows[index]);
        lv_obj_set_style_text_font(drawerLabels[index], UiTheme::bodyFont(), 0);
        lv_obj_set_width(drawerLabels[index], RAIL_WIDTH - 24);
        lv_label_set_long_mode(drawerLabels[index], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_align(drawerLabels[index], LV_ALIGN_LEFT_MID, 12, 0);
    }

    workspace = lv_obj_create(parent);
    lv_obj_set_pos(workspace, 0, UI_CONTENT_Y);
    lv_obj_set_size(workspace, DisplayConfig_width(), WORKSPACE_HEIGHT);
    setPanelBase(workspace, UiTheme::background());

    lv_obj_t *listPanel = lv_obj_create(workspace);
    lv_obj_set_pos(listPanel, WORKSPACE_MARGIN, WORKSPACE_MARGIN);
    lv_obj_set_size(
        listPanel,
        LIST_WIDTH,
        WORKSPACE_HEIGHT - WORKSPACE_MARGIN * 2
    );
    setPanelBase(listPanel, UiTheme::surface());
    UiTheme::styleCard(listPanel, false);
    lv_obj_set_style_clip_corner(listPanel, true, 0);

    workspaceTitle = lv_label_create(listPanel);
    lv_obj_set_style_text_font(workspaceTitle, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(workspaceTitle, UiTheme::text(), 0);
    lv_obj_set_width(workspaceTitle, LIST_WIDTH - 24);
    lv_label_set_long_mode(workspaceTitle, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(workspaceTitle, 12, 7);

    workspaceViewport = lv_obj_create(listPanel);
    lv_obj_set_pos(workspaceViewport, 0, WORKSPACE_TITLE_HEIGHT);
    lv_obj_set_size(workspaceViewport, LIST_WIDTH, LIST_VIEWPORT_HEIGHT);
    setPanelBase(workspaceViewport, UiTheme::surface());
    lv_obj_add_flag(workspaceViewport, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(workspaceViewport, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    lv_obj_add_flag(workspaceViewport, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(workspaceViewport, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(workspaceViewport, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(workspaceViewport, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_event_cb(workspaceViewport, itemInput, LV_EVENT_ALL, nullptr);

    workspaceSpacer = lv_obj_create(workspaceViewport);
    lv_obj_set_pos(workspaceSpacer, 0, 0);
    lv_obj_set_size(workspaceSpacer, 1, LIST_VIEWPORT_HEIGHT);
    setPanelBase(workspaceSpacer, UiTheme::surface());
    lv_obj_set_style_bg_opa(workspaceSpacer, LV_OPA_TRANSP, 0);

    for (int index = 0; index < ROW_POOL_SIZE; index++) {
        workspaceRows[index] = lv_obj_create(workspaceViewport);
        lv_obj_set_pos(workspaceRows[index], 0, index * ROW_HEIGHT);
        lv_obj_set_size(workspaceRows[index], LIST_WIDTH, ROW_HEIGHT);
        setPanelBase(workspaceRows[index], UiTheme::surface());
        lv_obj_clear_flag(workspaceRows[index], LV_OBJ_FLAG_CLICKABLE);

        workspaceLabels[index] = lv_label_create(workspaceRows[index]);
        lv_obj_set_style_text_font(workspaceLabels[index], UiTheme::bodyFont(), 0);
        lv_obj_set_width(workspaceLabels[index], LIST_WIDTH - 72);
        lv_label_set_long_mode(
            workspaceLabels[index],
            LV_LABEL_LONG_MODE_DOTS
        );
        lv_obj_align(workspaceLabels[index], LV_ALIGN_LEFT_MID, 12, 0);

        workspaceStars[index] = lv_image_create(workspaceRows[index]);
        lv_image_set_src(workspaceStars[index], &UI_STAR_ICON);
        lv_obj_set_style_image_recolor(
            workspaceStars[index], UiTheme::success(), 0);
        lv_obj_set_style_image_recolor_opa(
            workspaceStars[index], LV_OPA_COVER, 0);
        lv_obj_align(workspaceStars[index], LV_ALIGN_LEFT_MID, 12, 0);
        lv_obj_add_flag(workspaceStars[index], LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(workspaceStars[index], LV_OBJ_FLAG_CLICKABLE);

        workspaceChevrons[index] = lv_label_create(workspaceRows[index]);
        lv_obj_set_style_text_font(
            workspaceChevrons[index],
            UiTheme::bodyFont(),
            0
        );
        lv_label_set_text(workspaceChevrons[index], LV_SYMBOL_RIGHT);
        lv_obj_align(workspaceChevrons[index], LV_ALIGN_RIGHT_MID, -10, 0);
    }

    lv_obj_t *rail = lv_obj_create(workspace);
    lv_obj_set_pos(rail, DRAWER_X, 0);
    lv_obj_set_size(rail, RAIL_WIDTH, WORKSPACE_HEIGHT);
    setPanelBase(rail, UiTheme::surface());
    lv_obj_set_style_border_color(rail, UiTheme::border(), 0);
    lv_obj_set_style_border_side(rail, LV_BORDER_SIDE_LEFT, 0);
    lv_obj_set_style_border_width(rail, 1, 0);

    lv_obj_t *railTitle = lv_label_create(rail);
    lv_obj_set_style_text_font(railTitle, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(railTitle, UiTheme::muted(), 0);
    lv_label_set_text(railTitle, "SETTINGS");
    lv_obj_align(railTitle, LV_ALIGN_TOP_LEFT, 12, 11);

    const int categoryHeight =
        (WORKSPACE_HEIGHT - CATEGORY_TITLE_HEIGHT) / CATEGORY_CAPACITY;
    for (int index = 0; index < CATEGORY_CAPACITY; index++) {
        workspaceCategoryRows[index] = lv_obj_create(rail);
        lv_obj_set_pos(
            workspaceCategoryRows[index],
            0,
            CATEGORY_TITLE_HEIGHT + index * categoryHeight
        );
        lv_obj_set_size(
            workspaceCategoryRows[index],
            RAIL_WIDTH,
            categoryHeight
        );
        setPanelBase(workspaceCategoryRows[index], UiTheme::surface());
        lv_obj_add_flag(workspaceCategoryRows[index], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            workspaceCategoryRows[index],
            categoryInput,
            LV_EVENT_ALL,
            nullptr
        );

        workspaceCategoryLabels[index] = lv_label_create(
            workspaceCategoryRows[index]
        );
        lv_obj_set_style_text_font(
            workspaceCategoryLabels[index],
            UiTheme::bodyFont(),
            0
        );
        lv_obj_set_width(workspaceCategoryLabels[index], RAIL_WIDTH - 24);
        lv_label_set_long_mode(
            workspaceCategoryLabels[index],
            LV_LABEL_LONG_MODE_DOTS
        );
        lv_obj_align(
            workspaceCategoryLabels[index],
            LV_ALIGN_LEFT_MID,
            12,
            0
        );
    }
}

void release() {
    if (drawerOverlay != nullptr) lv_obj_delete(drawerOverlay);
    if (workspace != nullptr) lv_obj_delete(workspace);
    drawerOverlay = nullptr;
    drawerClip = nullptr;
    drawerPanel = nullptr;
    workspace = nullptr;
    workspaceTitle = nullptr;
    workspaceViewport = nullptr;
    workspaceSpacer = nullptr;
    memset(drawerRows, 0, sizeof(drawerRows));
    memset(drawerLabels, 0, sizeof(drawerLabels));
    memset(workspaceRows, 0, sizeof(workspaceRows));
    memset(workspaceLabels, 0, sizeof(workspaceLabels));
    memset(workspaceStars, 0, sizeof(workspaceStars));
    memset(workspaceChevrons, 0, sizeof(workspaceChevrons));
    memset(workspaceCategoryRows, 0, sizeof(workspaceCategoryRows));
    memset(workspaceCategoryLabels, 0, sizeof(workspaceCategoryLabels));
}

}  // namespace UiSettingsSplitLayout
