#include "UiManager.h"

#include <string.h>
#include <TFT_eSPI.h>
#include <lvgl.h>

#include "Config.h"
#include "Debug.h"
#include "DisplayConfig.h"
#include "SharedState.h"
#include "BatteryMonitor.h"
#include "BatterySafety.h"
#include "CrsfDeviceManager.h"
#include "DashboardClock.h"
#include "AlertCenter.h"
#include "UiCardGridView.h"
#include "UiDashboardView.h"
#include "UiGlobalActions.h"
#include "UiLiveTheme.h"
#include "UiNotificationView.h"
#include "UiChannelMonitorView.h"
#include "UiChannelEditorView.h"
#include "UiContextBarView.h"
#include "UiConfirmDialogView.h"
#include "UiCrsfCommandView.h"
#include "UiInputMonitorView.h"
#include "UiMenuView.h"
#include "UiSettingsSplitView.h"
#include "UiOutputTestSafetyView.h"
#include "UiPreflightView.h"
#include "UiServoView.h"
#include "UiTheme.h"
#include "UiValueEditorView.h"
#include "UiBootSplashView.h"
#include "UiAboutView.h"
#include "UiModelGarageView.h"
#include "UiModelSetupView.h"
#include "UiModelRenameView.h"
#include "UiModelImagePickerView.h"
#include "UiCurveEditorView.h"
#include "UiExpoEditorView.h"
#include "UiTouchInput.h"
#include "UiThemeSettingsView.h"
#include "RuntimeSafety.h"
#include "FirmwareInfo.h"

// ==========================================================
// FONTS
// ==========================================================

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_14);
LV_FONT_DECLARE(lv_font_montserrat_20);

// ==========================================================
// COLORS
// ==========================================================

#define C_BLACK       UiTheme::background()
#define C_NAVY        UiTheme::surface()
#define C_TAB_SEL     UiTheme::accent()
#define C_BORDER      UiTheme::border()
#define C_TRACK       UiTheme::track()
#define C_MINT        UiTheme::success()
#define C_CORAL       UiTheme::coral()
#define C_MUTED       UiTheme::muted()
#define C_WHITE       UiTheme::text()
#define C_YELLOW      UiTheme::warning()
#define C_RED         UiTheme::danger()

// ==========================================================
// DISPLAY DRIVER
// ==========================================================

static TFT_eSPI tft = TFT_eSPI();
// A 40-line partial buffer halves transaction setup churn during vertical
// scrolling without approaching the memory cost of a full framebuffer.
static lv_color_t lvBuf[DISPLAY_WIDTH * 40];

static uint32_t lvMillis() {
    return (uint32_t)millis();
}

// ==========================================================
// UI OBJECTS
// ==========================================================

static lv_obj_t *scr = nullptr;

static lv_obj_t *headerBar = nullptr;
static lv_obj_t *voltLbl = nullptr;
static lv_obj_t *safetyLbl = nullptr;
static lv_obj_t *headerAction = nullptr;
static lv_obj_t *headerActionLabel = nullptr;
static lv_obj_t *headerTitleLabel = nullptr;

static lv_obj_t *bottomDock = nullptr;
static lv_obj_t *bottomBgs[BOTTOM_COUNT];
static lv_obj_t *bottomLbls[BOTTOM_COUNT];
static lv_obj_t *bottomHits[BOTTOM_COUNT];
static int bottomActions[BOTTOM_COUNT] = {
    UI_GLOBAL_ACTION_DOCK_ELRS,
    UI_GLOBAL_ACTION_DOCK_SETTINGS
};
static bool bottomActionEnabled[BOTTOM_COUNT] = {true, true};
static BottomNavItem dashboardDockHighlight = BOTTOM_ELRS;
static bool dashboardDockMode = true;
static int bottomTouchIndex = -1;

static lv_obj_t *pageCont = nullptr;
static lv_obj_t *pagePanel = nullptr;
static lv_obj_t *pageLbl = nullptr;

static UiManager_ItemActivateFn itemActivateCallback = nullptr;
static UiManager_ItemFocusFn itemFocusCallback = nullptr;
static bool headerBackAvailable = false;
static bool contextSaveVisible = false;
static bool contextDoneVisible = false;

static void showDashboardDock();
static void showContextDock(bool showSave);
static void showContextDoneDock();

static void restoreContextDock() {
    if (contextDoneVisible) showContextDoneDock();
    else showContextDock(contextSaveVisible);
}

static void handleGlobalClick(lv_event_t *event) {
    if (itemActivateCallback == nullptr) return;
    const intptr_t action = (intptr_t)lv_event_get_user_data(event);
    if (action == UI_GLOBAL_ACTION_BACK && !headerBackAvailable) return;
    itemActivateCallback((int)action);
}

static void handleBottomInput(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (
        code != LV_EVENT_PRESSED &&
        code != LV_EVENT_RELEASED &&
        code != LV_EVENT_PRESS_LOST
    ) return;
    const intptr_t index = (intptr_t)lv_event_get_user_data(event);
    if (index < 0 || index >= BOTTOM_COUNT) return;
    if (!bottomActionEnabled[index]) return;

    if (code == LV_EVENT_PRESSED) {
        bottomTouchIndex = (int)index;
        if (dashboardDockMode) {
            dashboardDockHighlight = (BottomNavItem)index;
            showDashboardDock();
            if (itemFocusCallback != nullptr) {
                itemFocusCallback(bottomActions[index]);
            }
        } else {
            UiTheme::styleCard(bottomBgs[index], true);
            lv_obj_set_style_text_color(bottomLbls[index], C_WHITE, 0);
        }
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        bottomTouchIndex = -1;
        if (dashboardDockMode) showDashboardDock();
        else restoreContextDock();
        return;
    }

    if (itemActivateCallback == nullptr || bottomTouchIndex != index) return;
    bottomTouchIndex = -1;
    itemActivateCallback(bottomActions[index]);
}

static void setHeaderBackAvailable(bool available) {
    UiThemeSettingsView_hide();
    headerBackAvailable = available;
    if (headerActionLabel != nullptr) {
        lv_label_set_text(
            headerActionLabel,
            available ? LV_SYMBOL_LEFT "  BACK" : SOURCETX_PRODUCT_NAME
        );
    }
    if (!available && headerTitleLabel != nullptr) {
        lv_label_set_text(headerTitleLabel, "");
    }
}

static void showSubscreenHeader(const char *title) {
    setHeaderBackAvailable(true);
    if (headerBar != nullptr) lv_obj_remove_flag(headerBar, LV_OBJ_FLAG_HIDDEN);
    if (headerTitleLabel != nullptr) {
        lv_label_set_text(headerTitleLabel, title == nullptr ? "" : title);
    }
}

static void setBottomDockEnabled(bool enabled) {
    if (!enabled) UiContextBarView_hide();
    for (int index = 0; index < BOTTOM_COUNT; index++) {
        if (bottomBgs[index] == nullptr) continue;
        bottomActionEnabled[index] = enabled;
        if (enabled) {
            lv_obj_remove_flag(bottomBgs[index], LV_OBJ_FLAG_HIDDEN);
            if (bottomHits[index] != nullptr) {
                lv_obj_remove_flag(bottomHits[index], LV_OBJ_FLAG_HIDDEN);
                lv_obj_add_flag(bottomHits[index], LV_OBJ_FLAG_CLICKABLE);
            }
        } else {
            lv_obj_add_flag(bottomBgs[index], LV_OBJ_FLAG_HIDDEN);
            if (bottomHits[index] != nullptr) {
                lv_obj_add_flag(bottomHits[index], LV_OBJ_FLAG_HIDDEN);
                lv_obj_remove_flag(bottomHits[index], LV_OBJ_FLAG_CLICKABLE);
            }
        }
    }
}

static void setBottomAction(
    int index,
    const char *label,
    int action,
    bool enabled,
    bool highlighted
) {
    if (index < 0 || index >= BOTTOM_COUNT || bottomBgs[index] == nullptr) return;
    bottomActions[index] = action;
    bottomActionEnabled[index] = enabled;
    lv_label_set_text(bottomLbls[index], label != nullptr ? label : "");
    if (enabled) {
        lv_obj_remove_flag(bottomBgs[index], LV_OBJ_FLAG_HIDDEN);
        if (bottomHits[index] != nullptr) {
            lv_obj_remove_flag(bottomHits[index], LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(bottomHits[index], LV_OBJ_FLAG_CLICKABLE);
        }
    } else {
        lv_obj_add_flag(bottomBgs[index], LV_OBJ_FLAG_HIDDEN);
        if (bottomHits[index] != nullptr) {
            lv_obj_add_flag(bottomHits[index], LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(bottomHits[index], LV_OBJ_FLAG_CLICKABLE);
        }
    }
    UiTheme::styleCard(bottomBgs[index], highlighted);
    lv_obj_set_style_text_color(
        bottomLbls[index],
        highlighted ? C_WHITE : C_MUTED,
        0
    );
}

static void showDashboardDock() {
    dashboardDockMode = true;
    UiContextBarView_hide();
    if (bottomDock != nullptr) lv_obj_remove_flag(bottomDock, LV_OBJ_FLAG_HIDDEN);
    setBottomAction(
        BOTTOM_ELRS,
        DISPLAY_CLASS_SMALL ? "ELRS" : "ELRS MODULE",
        UI_GLOBAL_ACTION_DOCK_ELRS,
        true,
        dashboardDockHighlight == BOTTOM_ELRS
    );
    setBottomAction(
        BOTTOM_SETTINGS,
        DISPLAY_CLASS_SMALL ? "SET" : "SETTINGS",
        UI_GLOBAL_ACTION_DOCK_SETTINGS,
        true,
        dashboardDockHighlight == BOTTOM_SETTINGS
    );
}

static void showContextDock(bool showSave) {
    dashboardDockMode = false;
    contextSaveVisible = showSave;
    contextDoneVisible = false;
    if (bottomDock != nullptr) lv_obj_add_flag(bottomDock, LV_OBJ_FLAG_HIDDEN);
    if (showSave) UiContextBarView_showSave();
    else UiContextBarView_hide();
}

static void showContextDoneDock() {
    dashboardDockMode = false;
    contextSaveVisible = false;
    contextDoneVisible = true;
    if (bottomDock != nullptr) lv_obj_add_flag(bottomDock, LV_OBJ_FLAG_HIDDEN);
    UiContextBarView_showDone();
}

// ==========================================================
// TIMING
// ==========================================================

static unsigned long lastUiRefreshMs = 0;
static unsigned long lastBatteryRefreshMs = 0;
static unsigned long lastClockRefreshMs = 0;
static unsigned long lastPacketRateRefreshMs = 0;
static char dashboardPacketRate[16] = "--";
static bool dashboardPacketRateFromParameter = false;

// ==========================================================
// LVGL DISPLAY FLUSH
// ==========================================================

static void myDispFlush(
    lv_display_t *disp,
    const lv_area_t *area,
    uint8_t *pxMap
) {
    uint32_t w = lv_area_get_width(area);
    uint32_t h = lv_area_get_height(area);

    tft.startWrite();
    tft.setAddrWindow(area->x1, area->y1, w, h);
    tft.pushColors((uint16_t *)pxMap, w * h, true);
    tft.endWrite();

    lv_display_flush_ready(disp);
}

// ==========================================================
// OBJECT HELPERS
// ==========================================================

static lv_obj_t *createPanel(
    lv_obj_t *parent,
    int x,
    int y,
    int w,
    int h,
    lv_color_t bg
) {
    lv_obj_t *obj = lv_obj_create(parent);

    lv_obj_set_size(obj, w, h);
    lv_obj_set_pos(obj, x, y);

    lv_obj_set_style_bg_color(obj, bg, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);

    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);

    return obj;
}

static void setVisible(lv_obj_t *obj, bool visible) {
    if (obj == nullptr) return;

    if (visible) {
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

static void hideStandaloneViews() {
    UiConfirmDialogView_hide();
    UiAboutView_hide();
    UiModelGarageView_hide();
    UiModelSetupView_hide();
    UiModelRenameView_hide();
    UiModelImagePickerView_hide();
    UiCurveEditorView_hide();
    UiExpoEditorView_hide();
    UiChannelEditorView_hide();
    UiSettingsSplitView_hide();
}

// ==========================================================
// UI BUILD
// ==========================================================

static void buildHeader() {
    headerBar = createPanel(
        scr,
        0,
        0,
        DISPLAY_WIDTH,
        UI_HEADER_HEIGHT,
        UiTheme::header()
    );

    lv_obj_set_style_border_width(headerBar, 0, 0);

    headerAction = createPanel(
        headerBar,
        0,
        0,
        DISPLAY_CLASS_SMALL ? 58 : 104,
        UI_HEADER_HEIGHT,
        UiTheme::header()
    );
    lv_obj_add_flag(headerAction, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        headerAction,
        handleGlobalClick,
        LV_EVENT_CLICKED,
        reinterpret_cast<void *>((intptr_t)UI_GLOBAL_ACTION_BACK)
    );

    headerActionLabel = lv_label_create(headerAction);
    lv_obj_set_style_text_font(
        headerActionLabel,
        UiTheme::titleFont(),
        0
    );
    lv_obj_set_style_text_color(headerActionLabel, C_WHITE, 0);
    lv_obj_align(
        headerActionLabel,
        LV_ALIGN_LEFT_MID,
        DISPLAY_CLASS_SMALL ? 5 : 12,
        0
    );
    lv_label_set_text(headerActionLabel, SOURCETX_PRODUCT_NAME);

    headerTitleLabel = lv_label_create(headerBar);
    lv_obj_set_style_text_font(headerTitleLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(headerTitleLabel, C_WHITE, 0);
    lv_obj_set_width(headerTitleLabel, DISPLAY_CLASS_SMALL ? 60 : 248);
    lv_obj_set_style_text_align(headerTitleLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(headerTitleLabel, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(headerTitleLabel, LV_ALIGN_CENTER, 0, 0);
    lv_label_set_text(headerTitleLabel, "");

    voltLbl = lv_label_create(headerBar);
    lv_obj_set_style_text_font(
        voltLbl,
        UiTheme::titleFont(),
        0
    );
    lv_obj_set_style_text_color(voltLbl, C_WHITE, 0);
    lv_obj_align(voltLbl, LV_ALIGN_RIGHT_MID, DISPLAY_CLASS_SMALL ? -5 : -12, 0);
    lv_label_set_text(voltLbl, LV_SYMBOL_BATTERY_EMPTY " --.-V");

    safetyLbl = lv_label_create(headerBar);
    lv_obj_set_style_text_font(
        safetyLbl,
        DISPLAY_CLASS_SMALL ? &lv_font_montserrat_10 : &lv_font_montserrat_14,
        0
    );
    lv_obj_set_style_text_color(safetyLbl, C_YELLOW, 0);
    lv_obj_align(
        safetyLbl,
        LV_ALIGN_RIGHT_MID,
        DISPLAY_CLASS_SMALL ? -48 : -88,
        0
    );
    lv_label_set_text(safetyLbl, "SAFE");
}

static void buildBottomDock() {
    bottomDock = createPanel(
        scr,
        0,
        UI_DOCK_Y,
        DISPLAY_WIDTH,
        UI_DOCK_HEIGHT,
        UiTheme::backgroundBottom()
    );

    lv_obj_set_style_border_width(bottomDock, 0, 0);

    const char *items[BOTTOM_COUNT] = {
        DISPLAY_CLASS_SMALL ? "ELRS" : "ELRS MODULE",
        DISPLAY_CLASS_SMALL ? "SET" : "SETTINGS"
    };

    const int margin = DISPLAY_CLASS_SMALL ? 2 : 8;
    const int gap = DISPLAY_CLASS_SMALL ? 2 : 8;
    const int itemWidth =
        (DISPLAY_WIDTH - margin * 2 - gap * (BOTTOM_COUNT - 1)) /
        BOTTOM_COUNT;
    const int itemHeight = UI_DOCK_HEIGHT - (DISPLAY_CLASS_SMALL ? 2 : 6);

    for (int i = 0; i < BOTTOM_COUNT; i++) {
        bottomBgs[i] = createPanel(
            bottomDock,
            margin + i * (itemWidth + gap),
            DISPLAY_CLASS_SMALL ? 1 : 3,
            itemWidth,
            itemHeight,
            C_NAVY
        );

        UiTheme::styleCard(bottomBgs[i], false);
        lv_obj_clear_flag(bottomBgs[i], LV_OBJ_FLAG_CLICKABLE);

        bottomLbls[i] = lv_label_create(bottomBgs[i]);
        lv_obj_set_style_text_font(
            bottomLbls[i],
            UiTheme::bodyFont(),
            0
        );
        lv_obj_set_style_text_color(bottomLbls[i], C_MUTED, 0);
        lv_label_set_text(bottomLbls[i], items[i]);
        lv_obj_center(bottomLbls[i]);

        // Keep the dashboard-style inset card, but make the complete half of
        // the bottom dock its invisible touch target. This includes the four
        // edge pixels where real-world finger presses commonly land.
        bottomHits[i] = createPanel(
            bottomDock,
            i * (DISPLAY_WIDTH / BOTTOM_COUNT),
            0,
            DISPLAY_WIDTH / BOTTOM_COUNT,
            UI_DOCK_HEIGHT,
            UiTheme::backgroundBottom()
        );
        lv_obj_set_style_bg_opa(bottomHits[i], LV_OPA_TRANSP, 0);
        lv_obj_add_flag(bottomHits[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            bottomHits[i],
            handleBottomInput,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)i)
        );
    }
}

static void buildPage() {
    pageCont = createPanel(
        scr,
        0,
        UI_CONTENT_Y,
        DISPLAY_WIDTH,
        UI_CONTENT_HEIGHT,
        C_BLACK
    );
    UiTheme::styleScreen(pageCont);

    pagePanel = createPanel(
        pageCont,
#if DISPLAY_CLASS_SMALL
        3, 2, DISPLAY_WIDTH - 6, UI_CONTENT_HEIGHT - 4,
#else
        12, 10, DISPLAY_WIDTH - 24, UI_CONTENT_HEIGHT - 20,
#endif
        C_NAVY
    );
    UiTheme::styleCard(pagePanel, false);

    pageLbl = lv_label_create(pagePanel);
    lv_obj_set_style_text_font(pageLbl, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(pageLbl, C_WHITE, 0);
    lv_label_set_recolor(pageLbl, true);
    lv_obj_set_pos(pageLbl, DISPLAY_CLASS_SMALL ? 5 : 14, DISPLAY_CLASS_SMALL ? 4 : 12);
    lv_label_set_text(pageLbl, "");

    setVisible(pageCont, false);
}

// ==========================================================
// PUBLIC INIT
// ==========================================================

void UiManager_begin() {
    DEBUG_PRINTLN("[UI] Display hardware init");
    tft.init();
    tft.setRotation(DISPLAY_ROTATION);
    // Clear the panel's own GRAM while the backlight is still physically off.
    // This prevents controller power-up contents from becoming visible when
    // the backlight is enabled later.
    tft.fillScreen(TFT_BLACK);
    DEBUG_PRINTF(
        "[SYSTEM] ST7796U display ready: %dx%d, rotation %d, SPI 40MHz\n",
        tft.width(),
        tft.height(),
        DISPLAY_ROTATION
    );

    DEBUG_PRINTLN("[UI] LVGL core init");
    DEBUG_PRINTF(
        "[UI] PSRAM %s: %luK total, %luK free\n",
        psramFound() ? "ready" : "NOT FOUND",
        (unsigned long)(ESP.getPsramSize() / 1024UL),
        (unsigned long)(ESP.getFreePsram() / 1024UL)
    );
    lv_init();
    // LVGL 9 no longer supports the LV_TICK_CUSTOM configuration used by
    // LVGL 8. Register the Arduino clock explicitly before creating timers.
    lv_tick_set_cb(lvMillis);

    lv_display_t *disp = lv_display_create(DISPLAY_WIDTH, DISPLAY_HEIGHT);
    lv_display_set_flush_cb(disp, myDispFlush);
    lv_display_set_buffers(
        disp,
        lvBuf,
        nullptr,
        sizeof(lvBuf),
        LV_DISPLAY_RENDER_MODE_PARTIAL
    );
    UiTouchInput_begin();
    DashboardClock_begin();

    scr = lv_scr_act();

    UiTheme::styleScreen(scr);

    DEBUG_PRINTF("[UI] Building base views, heap %lu\n",
        (unsigned long)ESP.getFreeHeap());
    buildHeader();
    buildBottomDock();
    UiContextBarView_begin(scr);
    UiDashboardView_begin(scr);
    buildPage();
    UiCardGridView_begin(scr);
    UiMenuView_begin(scr);
    UiSettingsSplitView_begin(scr);
    UiThemeSettingsView_begin(scr);
    UiBootSplashView_begin(scr);
    UiAboutView_begin(scr);
    UiModelGarageView_begin(scr);
    UiModelSetupView_begin(scr);
    UiModelRenameView_begin(scr);
    UiModelImagePickerView_begin(scr);
    UiCurveEditorView_begin(scr);
    UiExpoEditorView_begin(scr);

    // Heavy/live editor screens are constructed only when first opened. Menu
    // touch actions are queued, so lazy construction no longer happens inside
    // LVGL's active touch callback.

    UiManager_updateBottomDock(BOTTOM_ELRS);
    UiManager_setDashboardFocus(DASH_FOCUS_NONE);
    UiManager_showDashboard();

    DEBUG_PRINTF("[SYSTEM] UiManager ready, heap %lu\n",
        (unsigned long)ESP.getFreeHeap());

    lv_mem_monitor_t lvMemory;
    lv_mem_monitor(&lvMemory);
    DEBUG_PRINTF(
        "[UI] LVGL pool: %luK free, %u%% used, %u%% fragmented\n",
        (unsigned long)(lvMemory.free_size / 1024UL),
        lvMemory.used_pct,
        lvMemory.frag_pct
    );
}

// ==========================================================
// PUBLIC UI CONTROL
// ==========================================================

void UiManager_updateBottomDock(BottomNavItem highlightedItem) {
    dashboardDockHighlight = highlightedItem;
    showDashboardDock();
}

void UiManager_setContextActions(bool showSave) {
    showContextDock(showSave);
}

void UiManager_setContextDone() {
    showContextDoneDock();
}

void UiManager_showConfirmation(
    const char *title,
    const char *message,
    const char *confirmText,
    bool showCancel,
    bool danger
) {
    UiConfirmDialogView_begin(scr);
    UiConfirmDialogView_show(
        title,
        message,
        confirmText,
        showCancel,
        danger
    );
}

void UiManager_hideConfirmation() {
    UiConfirmDialogView_hide();
}

bool UiManager_isConfirmationVisible() {
    return UiConfirmDialogView_isVisible();
}

void UiManager_applyTheme(UiThemeMode mode, UiAccentColor accent) {
    UiLiveTheme_apply(scr, mode, accent);
}

void UiManager_setDashboardFocus(DashboardFocus focus) {
    UiDashboardView_setFocus(focus);
}

void UiManager_setModelLabel(
    uint8_t modelIndex,
    const char *modelName,
    const char *vehicleDescription,
    ModelImageId imageId
) {
    UiDashboardView_setModel(
        modelIndex,
        modelName,
        vehicleDescription,
        imageId
    );
}

void UiManager_setDashboardTimer(
    uint8_t timerIndex,
    const ModelTimerSnapshot &timer
) {
    UiDashboardView_setTimer(timerIndex, timer);
}

void UiManager_showBootSplash() {
    hideStandaloneViews();
    setHeaderBackAvailable(false);
    setVisible(headerBar, false);
    setBottomDockEnabled(false);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiBootSplashView_show();
}

void UiManager_showDashboard() {
    hideStandaloneViews();
    setHeaderBackAvailable(false);
    setVisible(headerBar, false);
    showDashboardDock();
    UiBootSplashView_hide();
    UiDashboardView_show();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
}

void UiManager_showSettingsDrawer(
    const char *const categories[],
    int categoryCount,
    int selectedCategory
) {
    const bool animate = !UiSettingsSplitView_isDrawerVisible();
    UiManager_showDashboard();
    dashboardDockHighlight = BOTTOM_SETTINGS;
    showDashboardDock();
    UiSettingsSplitView_showDrawer(
        categories,
        categoryCount,
        selectedCategory,
        animate
    );
}

void UiManager_showSettingsWorkspace(
    const char *categoryTitle,
    const char *const categories[],
    int categoryCount,
    int selectedCategory,
    const char *const items[],
    int itemCount,
    int selectedItem,
    bool categoryFocused
) {
    hideStandaloneViews();
    showSubscreenHeader("SETTINGS");
    showContextDock(false);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiSettingsSplitView_showWorkspace(
        categoryTitle,
        categories,
        categoryCount,
        selectedCategory,
        items,
        itemCount,
        selectedItem,
        categoryFocused
    );
}

void UiManager_showPage(const char *title, const char *text) {
    hideStandaloneViews();
    showSubscreenHeader(title);
    showContextDock(false);
    UiDashboardView_hide();
    setVisible(pageCont, true);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();

    if (pageLbl != nullptr) {
        // Pages are rendered only by the UI task. Keeping this reusable buffer
        // off the loop-task stack leaves more headroom for deep settings views.
        static char themedText[768];
        UiTheme::formatRecolorText(text, themedText, sizeof(themedText));
        lv_label_set_text(pageLbl, themedText);
    }
}

void UiManager_showAbout(int selectedAction) {
    hideStandaloneViews();
    showSubscreenHeader("ABOUT");
    showContextDock(false);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiAboutView_show(selectedAction);
}

void UiManager_showModelGarage(
    const char *const labels[],
    int modelCount,
    int selectedIndex,
    int activeIndex,
    const char *footer,
    bool createAvailable,
    bool pasteAvailable,
    bool deleteAvailable
) {
    hideStandaloneViews();
    showSubscreenHeader("MODEL SELECT");
    dashboardDockMode = false;
    contextSaveVisible = false;
    contextDoneVisible = false;
    if (bottomDock != nullptr) lv_obj_add_flag(bottomDock, LV_OBJ_FLAG_HIDDEN);
    UiContextBarView_showModelSelect(
        createAvailable,
        pasteAvailable,
        deleteAvailable
    );
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiModelGarageView_show(
        labels, modelCount, selectedIndex, activeIndex, footer
    );
}

void UiManager_showModelSetup(
    uint8_t modelIndex,
    const char *modelName,
    const char *description,
    ModelImageId imageId,
    bool active,
    int selectedAction
) {
    hideStandaloneViews();
    char title[20];
    snprintf(title, sizeof(title), "MODEL %02u", modelIndex);
    showSubscreenHeader(title);
    showContextDock(false);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiModelSetupView_show(
        modelIndex,
        modelName,
        description,
        imageId,
        active,
        selectedAction
    );
}

void UiManager_showModelTemplates(
    uint8_t modelIndex,
    const char *modelName,
    const char *description,
    ModelImageId imageId,
    bool active,
    const char *const templateNames[],
    int templateCount,
    int selectedTemplate
) {
    hideStandaloneViews();
    showSubscreenHeader("MODEL TEMPLATE");
    showContextDock(false);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiModelSetupView_showTemplates(
        modelIndex,
        modelName,
        description,
        imageId,
        active,
        templateNames,
        templateCount,
        selectedTemplate
    );
}

void UiManager_showModelRename(
    uint8_t modelIndex,
    const char *fieldName,
    const char *name,
    uint8_t cursor,
    uint8_t maximumLength
) {
    hideStandaloneViews();
    showSubscreenHeader(
        fieldName != nullptr && strcmp(fieldName, "VEHICLE DESCRIPTION") == 0
            ? "VEHICLE DESCRIPTION"
            : "RENAME MODEL"
    );
    showContextDoneDock();
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiModelRenameView_show(
        modelIndex,
        fieldName,
        name,
        cursor,
        maximumLength
    );
}

void UiManager_showTextKeyboard(
    const char *title,
    const char *context,
    const char *fieldName,
    const char *text,
    uint8_t cursor,
    uint8_t maximumLength,
    bool passwordMode
) {
    hideStandaloneViews();
    showSubscreenHeader(title != nullptr ? title : "TEXT ENTRY");
    showContextDoneDock();
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiModelRenameView_showText(
        context,
        fieldName,
        text,
        cursor,
        maximumLength,
        passwordMode
    );
}

void UiManager_showModelImagePicker(ModelImageId selected) {
    hideStandaloneViews();
    showSubscreenHeader("MODEL IMAGE");
    showContextDock(false);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiModelImagePickerView_show(selected);
}

void UiManager_showThrottleCurve(
    const ThrottleCurveConfig &curve,
    bool reverseCurve,
    int selectedIndex
) {
    hideStandaloneViews();
    showSubscreenHeader(
        reverseCurve ? "BRAKE / REVERSE CURVE" : "THROTTLE CURVE"
    );
    showContextDock(false);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiCurveEditorView_show(curve, reverseCurve, selectedIndex);
}

void UiManager_showDrExpoEditor(
    const ModelConfig &model,
    int channelIndex,
    bool editingRate
) {
    hideStandaloneViews();
    showSubscreenHeader("DR / EXPO");
    showContextDock(false);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiExpoEditorView_show(model, channelIndex, editingRate);
}

void UiManager_showChannelEditor(
    const char *title,
    int channelIndex,
    bool channelFocused,
    const UiValueEditorField fields[],
    int fieldCount,
    int selectedField,
    const UiValueEditorActions &actions
) {
    hideStandaloneViews();
    showSubscreenHeader(title);
    showContextDock(false);
    UiChannelEditorView_begin(scr);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiChannelEditorView_show(
        channelIndex,
        channelFocused,
        fields,
        fieldCount,
        selectedField,
        actions
    );
}

void UiManager_showMenuList(
    const char *title,
    const char *subtitle,
    const char *const items[],
    int itemCount,
    int selectedIndex,
    const char *footer
) {
    hideStandaloneViews();
    showSubscreenHeader(title);
    showContextDock(false);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiMenuView_show(title, subtitle, items, itemCount, selectedIndex, footer);
}

void UiManager_showCardGrid(
    const char *title,
    const char *const items[],
    int itemCount,
    int selectedIndex
) {
    hideStandaloneViews();
    showSubscreenHeader(title);
    showContextDock(false);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiCardGridView_show(title, items, itemCount, selectedIndex);
}

void UiManager_showThemeSettings(
    UiThemeMode mode,
    UiAccentColor accent,
    int selectedRow
) {
    hideStandaloneViews();
    showSubscreenHeader("THEME SETTINGS");
    showContextDock(false);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiThemeSettingsView_show(mode, accent, selectedRow);
}

void UiManager_showValueEditor(
    const char *title,
    const char *context,
    const UiValueEditorField fields[],
    int fieldCount,
    int selectedField,
    const UiValueEditorActions &actions
) {
    hideStandaloneViews();
    showSubscreenHeader(title);
    showContextDock(false);
    UiValueEditorView_begin(scr);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiValueEditorView_show(
        title,
        context,
        fields,
        fieldCount,
        selectedField,
        actions
    );
}

void UiManager_showChannelMonitor(uint8_t bank) {
    hideStandaloneViews();
    showSubscreenHeader("CHANNEL MONITOR");
    showContextDock(false);
    UiChannelMonitorView_begin(scr);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiChannelMonitorView_show(bank);
}

void UiManager_showInputMonitor() {
    hideStandaloneViews();
    showSubscreenHeader("INPUT MONITOR");
    showContextDock(false);
    UiInputMonitorView_begin(scr);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiInputMonitorView_show();
}

void UiManager_showServoView() {
    hideStandaloneViews();
    showSubscreenHeader("SERVO VIEW");
    showContextDock(false);
    UiServoView_begin(scr);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiServoView_show();
}

void UiManager_showOutputTestSafetyCheck() {
    hideStandaloneViews();
    showSubscreenHeader("OUTPUT TEST");
    showContextDock(false);
    UiOutputTestSafetyView_begin(scr);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiOutputTestSafetyView_show();
}

void UiManager_updateOutputTestSafetyCheck(
    const OutputTestSafetySnapshot &snapshot,
    int throttlePercent,
    bool throttleMapped
) {
    UiOutputTestSafetyView_update(snapshot, throttlePercent, throttleMapped);
}

void UiManager_showStartupPreflight(
    const StartupPreflightSnapshot &snapshot
) {
    hideStandaloneViews();
    setHeaderBackAvailable(false);
    setVisible(headerBar, false);
    setBottomDockEnabled(false);
    UiPreflightView_begin(scr);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_show();
    UiPreflightView_update(snapshot);
}

void UiManager_showCrsfCommand(
    const char *commandName,
    const char *stateText,
    const char *detailText,
    const char *actionText,
    uint8_t holdProgress,
    bool danger
) {
    hideStandaloneViews();
    showSubscreenHeader("ELRS COMMAND");
    showContextDock(false);
    UiCrsfCommandView_begin(scr);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiInputMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiPreflightView_hide();
    UiCrsfCommandView_show(
        commandName,
        stateText,
        detailText,
        actionText,
        holdProgress,
        danger
    );
}

bool UiManager_isCrsfCommandActionHeld() {
    return UiCrsfCommandView_isActionHeld();
}

void UiManager_setItemActivateCallback(UiManager_ItemActivateFn callback) {
    itemActivateCallback = callback;
    UiContextBarView_setActivateCallback(callback);
    UiConfirmDialogView_setActivateCallback(callback);
    UiMenuView_setActivateCallback(callback);
    UiCardGridView_setActivateCallback(callback);
    UiValueEditorView_setActivateCallback(callback);
    UiOutputTestSafetyView_setActivateCallback(callback);
    UiPreflightView_setActivateCallback(callback);
    UiNotificationView_setActivateCallback(callback);
    UiDashboardView_setActivateCallback(callback);
    UiThemeSettingsView_setActivateCallback(callback);
    UiAboutView_setActivateCallback(callback);
    UiModelGarageView_setActivateCallback(callback);
    UiModelSetupView_setActivateCallback(callback);
    UiModelRenameView_setActivateCallback(callback);
    UiModelImagePickerView_setActivateCallback(callback);
    UiCurveEditorView_setActivateCallback(callback);
    UiExpoEditorView_setActivateCallback(callback);
    UiSettingsSplitView_setActivateCallback(callback);
    UiChannelEditorView_setActivateCallback(callback);
}

void UiManager_setItemFocusCallback(UiManager_ItemFocusFn callback) {
    itemFocusCallback = callback;
    UiMenuView_setFocusCallback(callback);
    UiCardGridView_setFocusCallback(callback);
    UiDashboardView_setFocusCallback(callback);
    UiThemeSettingsView_setFocusCallback(callback);
    UiAboutView_setFocusCallback(callback);
    UiValueEditorView_setFocusCallback(callback);
    UiModelGarageView_setFocusCallback(callback);
    UiModelSetupView_setFocusCallback(callback);
    UiModelImagePickerView_setFocusCallback(callback);
    UiCurveEditorView_setFocusCallback(callback);
    UiSettingsSplitView_setFocusCallback(callback);
    UiChannelEditorView_setFocusCallback(callback);
}

// ==========================================================
// DASHBOARD UPDATE
// ==========================================================

static const char *batterySymbol(uint8_t percent) {
    if (percent >= 85) return LV_SYMBOL_BATTERY_FULL;
    if (percent >= 65) return LV_SYMBOL_BATTERY_3;
    if (percent >= 40) return LV_SYMBOL_BATTERY_2;
    if (percent >= 15) return LV_SYMBOL_BATTERY_1;
    return LV_SYMBOL_BATTERY_EMPTY;
}

static void updateBatteryUi() {
    if (voltLbl == nullptr) return;

    const BatterySafetySnapshot battery = BatterySafety_snapshot();

    char vbuf[32];

    if (!battery.sensorOk) {
        snprintf(vbuf, sizeof(vbuf), "%s --.-V", LV_SYMBOL_BATTERY_EMPTY);
    } else {
        snprintf(
            vbuf,
            sizeof(vbuf),
            "%s %.1fV",
            batterySymbol(battery.percent),
            battery.voltage
        );
    }

    lv_label_set_text(voltLbl, vbuf);
    if (UiDashboardView_isVisible()) {
        UiDashboardView_setTxBattery(
            battery.voltage,
            battery.percent,
            battery.sensorOk
        );
    }
}

static void updateDashboardClock() {
    if (!UiDashboardView_isVisible()) return;
    char timeText[16];
    char dateText[20];
    DashboardClock_format(
        timeText,
        sizeof(timeText),
        dateText,
        sizeof(dateText)
    );
    UiDashboardView_setClock(timeText, dateText);
}

static void updatePacketRateCache(unsigned long now) {
    if (now - lastPacketRateRefreshMs < 1000UL) return;
    lastPacketRateRefreshMs = now;
    for (uint8_t id = 1; id <= CRSF_PARAMETER_CACHE_MAX; id++) {
        CrsfParameterSnapshot parameter;
        if (!CrsfDeviceManager_getParameter(id, parameter)) continue;
        if (strcmp(parameter.name, "Packet Rate") != 0) continue;
        if (parameter.valueText[0] != '\0') {
            snprintf(
                dashboardPacketRate,
                sizeof(dashboardPacketRate),
                "%.15s",
                parameter.valueText
            );
        } else if (parameter.unit[0] != '\0') {
            snprintf(
                dashboardPacketRate,
                sizeof(dashboardPacketRate),
                "%ld%s",
                (long)parameter.value,
                parameter.unit
            );
        }
        dashboardPacketRateFromParameter = true;
        return;
    }
}

static void updatePacketRateFallback(uint8_t rfMode) {
    if (dashboardPacketRateFromParameter) return;
    // ELRS link-statistics RF mode indexes. The exact parameter text, once
    // loaded by the ELRS menu, always takes precedence over this live fallback.
    static const char *const RATE_LABELS[] = {
        "4Hz", "25Hz", "50Hz", "100Hz", "100Hz F",
        "150Hz", "200Hz", "250Hz", "333Hz F", "500Hz",
        "D250", "D500", "F500", "F1000", "D50"
    };
    if (rfMode < sizeof(RATE_LABELS) / sizeof(RATE_LABELS[0])) {
        snprintf(
            dashboardPacketRate,
            sizeof(dashboardPacketRate),
            "%s",
            RATE_LABELS[rfMode]
        );
    } else {
        snprintf(
            dashboardPacketRate,
            sizeof(dashboardPacketRate),
            "MODE %u",
            rfMode
        );
    }
}

static void updateTelemetryUi() {
    if (!UiDashboardView_isVisible()) return;
    TelemetryState telemetry;
    if (!SharedState_getTelemetry(telemetry, 0)) {
        return;
    }

    if (telemetry.online) {
        updatePacketRateCache(millis());
        updatePacketRateFallback(telemetry.rfMode);
    }
    UiDashboardView_setTelemetry(telemetry, dashboardPacketRate);
}

static void updateSafetyUi() {
    if (safetyLbl == nullptr) return;
    const RuntimeSafetySnapshot safety = RuntimeSafety_snapshot();
    if (safety.startupInhibit) {
        lv_label_set_text(safetyLbl, "LOCK");
        lv_obj_set_style_text_color(safetyLbl, C_YELLOW, 0);
        setVisible(safetyLbl, true);
    } else if (safety.throttleHoldActive) {
        lv_label_set_text(safetyLbl, "TH HOLD");
        lv_obj_set_style_text_color(safetyLbl, C_RED, 0);
        setVisible(safetyLbl, true);
    } else {
        setVisible(safetyLbl, false);
    }
}

static void updateChannelBars() {
    const bool dashboardVisible = UiDashboardView_isVisible();
    const bool monitorVisible = UiChannelMonitorView_isVisible();
    const bool servoVisible = UiServoView_isVisible();
    const bool inputVisible = UiInputMonitorView_isVisible();
    if (!dashboardVisible && !monitorVisible && !servoVisible && !inputVisible) {
        return;
    }

    RcChannelState rc;

    if (!SharedState_getRcSnapshot(rc, 0)) {
        return;
    }

    if (dashboardVisible) {
        UiDashboardView_setChannels(rc.channels, CRSF_CHANNEL_COUNT);
    }

    if (dashboardVisible || monitorVisible || servoVisible || inputVisible) {
        ModelConfig model;
        uint8_t modelIndex = 1;
        if (SharedState_getActiveModel(model, modelIndex, 0)) {
            if (monitorVisible) {
                UiChannelMonitorView_update(
                    model,
                    rc.channels,
                    CRSF_CHANNEL_COUNT
                );
            }
            if (servoVisible) {
                UiServoView_update(model, rc);
            }
            if (inputVisible) {
                UiInputMonitorView_update(
                    ControlRouter_buildSnapshot(model, rc)
                );
            }
        }
    }
}

// ==========================================================
// UPDATE
// ==========================================================

void UiManager_update() {
    unsigned long now = millis();

    SystemMode mode = SharedState_getSystemMode();

    if (now - lastUiRefreshMs >= UI_REFRESH_PERIOD_MS) {
        lastUiRefreshMs = now;

        if (mode == SYSTEM_MODE_TX) {
            updateTelemetryUi();
            updateChannelBars();
            updateSafetyUi();
        }
    }

    if (now - lastBatteryRefreshMs >= BATTERY_REFRESH_MS) {
        lastBatteryRefreshMs = now;
        updateBatteryUi();
    }

    if (now - lastClockRefreshMs >= 1000UL) {
        lastClockRefreshMs = now;
        updateDashboardClock();
    }

    AlertSnapshot alert = AlertCenter_current();
    // Allow the short branding animation to complete cleanly. Any queued boot
    // faults appear immediately after the dashboard is revealed.
    if (UiBootSplashView_isVisible()) alert.visible = false;
    if (alert.visible) UiNotificationView_begin(scr);
    UiNotificationView_update(alert);
}
