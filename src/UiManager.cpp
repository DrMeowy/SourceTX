#include "UiManager.h"

#include <string.h>
#include "DisplayHardware.h"
#include "DisplayOrientation.h"
#include "CoreHardwareSettings.h"
#include <lvgl.h>

#include "Config.h"
#include "Debug.h"
#include "DisplayConfig.h"
#include "SharedState.h"
#include "BatteryMonitor.h"
#include "BatterySafety.h"
#include "CrsfDeviceManager.h"
#include "CrsfPacketRateLabel.h"
#include "DashboardClock.h"
#include "DashboardDataSourceRuntime.h"
#include "DashboardWidgetRuntime.h"
#include "AlertCenter.h"
#include "UiCardGridView.h"
#include "UiDashboardView.h"
#include "UiGlobalActions.h"
#include "UiLiveTheme.h"
#include "UiNotificationView.h"
#include "UiChannelMonitorView.h"
#include "UiChannelEditorView.h"
#include "UiChannelToggleView.h"
#include "UiInputMapView.h"
#include "UiContextBarView.h"
#include "UiConfirmDialogView.h"
#include "UiCrsfCommandView.h"
#include "UiCrsfParameterDialogView.h"
#include "UiMenuView.h"
#include "UiTabbedMenuView.h"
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
#include "ModelImageCatalog.h"
#include "UiCurveEditorView.h"
#include "UiExpoEditorView.h"
#include "UiTouchInput.h"
#include "UiThemeSettingsView.h"
#include "UiTwoColumnPageView.h"
#include "RuntimeControlManager.h"
#include "UiRuntimeToastView.h"
#include "UiRuntimeUpdater.h"
#include "RxBatteryCalibration.h"
#include "FirmwareInfo.h"
#include "FirmwareUpdateView.h"
#include "UiTelemetryOverviewView.h"
#include "ReceiverMatchView.h"

LV_FONT_DECLARE(lv_font_montserrat_20);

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

static DisplayDriver &tft = DisplayHardware;
// LVGL 9 lv_color_t is three bytes even on RGB565. Keep this buffer 16-bit.
static uint16_t lvBuf[DISPLAY_WIDTH * 60];

static uint32_t lvMillis() {
    return (uint32_t)millis();
}

static lv_obj_t *scr = nullptr;
static lv_display_t *lvDisplay = nullptr;

static lv_obj_t *headerBar = nullptr;
static lv_obj_t *voltLbl = nullptr;
static lv_obj_t *headerAction = nullptr;
static lv_obj_t *headerActionLabel = nullptr;
static lv_obj_t *headerTitleLabel = nullptr;

static lv_obj_t *bottomDock = nullptr;
static lv_obj_t *bottomBgs[BOTTOM_COUNT];
static lv_obj_t *bottomLbls[BOTTOM_COUNT];
static lv_obj_t *bottomHits[BOTTOM_COUNT];
static int bottomActions[BOTTOM_COUNT] = {
    UI_GLOBAL_ACTION_DOCK_TELEMETRY,
    UI_GLOBAL_ACTION_DOCK_SETTINGS
};
static bool bottomActionEnabled[BOTTOM_COUNT] = {true, true};
static BottomNavItem dashboardDockHighlight = BOTTOM_TELEMETRY;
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
static bool displayBootstrapReady = false;
static bool interfaceViewsReady = false;

static void showDashboardDock();
static void showContextDock(bool showSave);
static void showContextDoneDock();

static void handleDashboardBuilderAction(int action) {
    if (itemActivateCallback != nullptr) itemActivateCallback(action);
}

static void handleDashboardBuilderSelection(uint8_t widgetIndex) {
    if (itemActivateCallback != nullptr) {
        itemActivateCallback(
            UI_DASHBOARD_BUILDER_WIDGET_BASE + widgetIndex);
    }
}

static void showDashboardBuilderNotice(
    const char *title,
    const char *detail
) {
    UiRuntimeToastView_show(title, detail);
}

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
        const char *next = available
            ? LV_SYMBOL_LEFT "  BACK"
            : SOURCETX_PRODUCT_NAME;
        if (strcmp(lv_label_get_text(headerActionLabel), next) != 0) {
            lv_label_set_text(headerActionLabel, next);
        }
    }
    if (!available && headerTitleLabel != nullptr) {
        if (lv_label_get_text(headerTitleLabel)[0] != '\0') {
            lv_label_set_text(headerTitleLabel, "");
        }
    }
}

static void showSubscreenHeader(const char *title) {
    setHeaderBackAvailable(true);
    if (headerBar != nullptr) lv_obj_remove_flag(headerBar, LV_OBJ_FLAG_HIDDEN);
    if (headerTitleLabel != nullptr) {
        const char *next = title == nullptr ? "" : title;
        if (strcmp(lv_label_get_text(headerTitleLabel), next) != 0) {
            lv_label_set_text(headerTitleLabel, next);
        }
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
        BOTTOM_TELEMETRY,
        "TELEM",
        UI_GLOBAL_ACTION_DOCK_TELEMETRY,
        true,
        dashboardDockHighlight == BOTTOM_TELEMETRY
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

static bool displayTransactionActive = false;

static void myDispFlush(
    lv_display_t *disp,
    const lv_area_t *area,
    uint8_t *pxMap
) {
    uint32_t w = lv_area_get_width(area);
    uint32_t h = lv_area_get_height(area);

    // LVGL divides a large invalidated area into several partial flushes. Keep chip-select and the SPI
    // transaction open across that complete refresh instead of reopening the bus for every strip.
    if (!displayTransactionActive) {
        tft.startWrite();
        displayTransactionActive = true;
    }
    tft.setAddrWindow(area->x1, area->y1, w, h);
    tft.writePixels((const uint16_t *)pxMap, w * h);
    if (lv_display_flush_is_last(disp)) {
        tft.endWrite();
        displayTransactionActive = false;
    }

    lv_display_flush_ready(disp);
}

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
    const bool hidden = lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN);
    if (visible && hidden) {
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else if (!visible && !hidden) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

enum class AuxiliaryView : uint8_t {
    None,
    CardGrid,
    TabbedMenu,
    ThemeSettings,
    ChannelToggle
};

static void releaseAuxiliaryViews(AuxiliaryView keep = AuxiliaryView::None) {
    if (keep != AuxiliaryView::CardGrid) UiCardGridView_release();
    if (keep != AuxiliaryView::TabbedMenu) UiTabbedMenuView_release();
    if (keep != AuxiliaryView::ThemeSettings) UiThemeSettingsView_release();
    if (keep != AuxiliaryView::ChannelToggle) UiChannelToggleView_release();
}

static void hideStandaloneViews(
    bool preserveFirmwareUpdate = false,
    AuxiliaryView keep = AuxiliaryView::None
) {
    DashboardWidgetRuntime_setSelectionCallback(nullptr);
    DashboardWidgetRuntime_setMoveCallback(nullptr);
    DashboardWidgetRuntime_hide();
    UiConfirmDialogView_hide();
    if (!preserveFirmwareUpdate) FirmwareUpdateView_hide();
    UiAboutView_hide();
    UiModelGarageView_hide();
    UiModelSetupView_hide();
    UiModelRenameView_hide();
    UiCurveEditorView_hide();
    UiExpoEditorView_hide();
    UiChannelEditorView_hide();
    if (keep != AuxiliaryView::ChannelToggle) UiChannelToggleView_hide();
    UiInputMapView_hide();
    if (keep != AuxiliaryView::TabbedMenu) UiTabbedMenuView_hide();
    UiSettingsSplitView_hide();
    UiTelemetryOverviewView_hide();
    UiCrsfParameterDialogView_hide();
    UiCrsfParameterDialogView_release();
    UiTwoColumnPageView_hide();
    if (keep != AuxiliaryView::CardGrid) UiCardGridView_hide();
    if (keep != AuxiliaryView::ThemeSettings) UiThemeSettingsView_hide();
    releaseAuxiliaryViews(keep);
}

// Keep navigation infrastructure and the dashboard resident, but reclaim expensive editors after a complete
// workflow returns home. These views are rebuilt on demand outside LVGL's touch callback.
static void releaseTransientViews() {
    // These full-screen workflows used to be hidden only. Their LVGL trees then remained allocated for the rest
    // of the session, so opening many screens could permanently raise LVGL usage and fragmentation.
    UiAboutView_release();
    UiConfirmDialogView_release();
    UiCrsfCommandView_release();
    FirmwareUpdateView_release();
    UiOutputTestSafetyView_release();
    UiPreflightView_release();
    ReceiverMatchView_release();
    UiModelGarageView_release();
    UiModelSetupView_release();
    UiModelRenameView_release();
    UiCurveEditorView_release();
    UiExpoEditorView_release();
    UiChannelEditorView_release();
    UiInputMapView_release();
    UiChannelMonitorView_release();
    UiServoView_release();
    UiTelemetryOverviewView_release();
    UiValueEditorView_release();
    UiTwoColumnPageView_release();
}

static void releaseBaseViews() {
    UiLiveTheme_cancel();
    releaseTransientViews();
    releaseAuxiliaryViews();
    DashboardWidgetRuntime_destroy();
    UiNotificationView_release();
    UiDashboardView_release();
    UiContextBarView_release();
    UiMenuView_release();
    UiSettingsSplitView_release();
    UiRuntimeToastView_release();
    UiBootSplashView_release();

    if (headerBar != nullptr) lv_obj_delete(headerBar);
    if (bottomDock != nullptr) lv_obj_delete(bottomDock);
    if (pageCont != nullptr) lv_obj_delete(pageCont);
    headerBar = nullptr;
    voltLbl = nullptr;
    headerAction = nullptr;
    headerActionLabel = nullptr;
    headerTitleLabel = nullptr;
    bottomDock = nullptr;
    memset(bottomBgs, 0, sizeof(bottomBgs));
    memset(bottomLbls, 0, sizeof(bottomLbls));
    memset(bottomHits, 0, sizeof(bottomHits));
    pageCont = nullptr;
    pagePanel = nullptr;
    pageLbl = nullptr;
    bottomTouchIndex = -1;
    interfaceViewsReady = false;
}

static void buildHeader() {
    headerBar = createPanel(
        scr,
        0,
        0,
        DisplayConfig_width(),
        UI_HEADER_HEIGHT,
        UiTheme::header()
    );

    lv_obj_set_style_border_width(headerBar, 0, 0);

    headerAction = createPanel(
        headerBar,
        0,
        0,
        DISPLAY_CLASS_SMALL ? 58 :
            (DisplayConfig_isPortrait() ? 82 : 104),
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
    // Enlarge the shared back target without changing the visual header.
    lv_obj_set_ext_click_area(headerAction, DISPLAY_CLASS_SMALL ? 4 : 8);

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
    lv_obj_set_width(headerTitleLabel, DISPLAY_CLASS_SMALL ? 60 :
        (DisplayConfig_isPortrait() ? 128 : 248));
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
}

static void buildBottomDock() {
    bottomDock = createPanel(
        scr,
        0,
        DisplayConfig_dockY(),
        DisplayConfig_width(),
        UI_DOCK_HEIGHT,
        UiTheme::backgroundBottom()
    );

    lv_obj_set_style_border_width(bottomDock, 0, 0);

    const char *items[BOTTOM_COUNT] = {
        "TELEM",
        DISPLAY_CLASS_SMALL ? "SET" : "SETTINGS"
    };

    const int margin = DISPLAY_CLASS_SMALL ? 2 : 8;
    const int gap = DISPLAY_CLASS_SMALL ? 2 : 8;
    const int itemWidth =
        (DisplayConfig_width() - margin * 2 - gap * (BOTTOM_COUNT - 1)) /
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

        // Keep the dashboard-style inset card, but make the complete half of the bottom dock its invisible touch
        // target. This includes the four edge pixels where real-world finger presses commonly land.
        bottomHits[i] = createPanel(
            bottomDock,
            i * (DisplayConfig_width() / BOTTOM_COUNT),
            0,
            DisplayConfig_width() / BOTTOM_COUNT,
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
        DisplayConfig_width(),
        DisplayConfig_contentHeight(),
        C_BLACK
    );
    UiTheme::styleScreen(pageCont);

    pagePanel = createPanel(
        pageCont,
#if DISPLAY_CLASS_SMALL
        3, 2, DisplayConfig_width() - 6, DisplayConfig_contentHeight() - 4,
#else
        12, 10, DisplayConfig_width() - 24,
        DisplayConfig_contentHeight() - 20,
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

void UiManager_beginBootstrap() {
    if (displayBootstrapReady) return;
    DEBUG_PRINTLN("[UI] Display hardware init");
    const CoreHardwareSettings &hardware = CoreHardwareSettings_current();
    DisplayHardwareConfig displayConfig;
    displayConfig.mosiPin = hardware.displayMosiPin;
    displayConfig.sclkPin = hardware.displaySclkPin;
    displayConfig.misoPin = hardware.displayMisoPin;
    displayConfig.csPin = hardware.displayCsPin;
    displayConfig.dcPin = hardware.displayDcPin;
    displayConfig.rstPin = hardware.displayResetPin;
    displayConfig.rotation = (uint8_t)DisplayOrientation_current();
    tft.init(displayConfig);
    // Clear panel GRAM before enabling the backlight.
    tft.fillScreen(0x0000);
    DEBUG_PRINTF(
        "[SYSTEM] ST7796U display ready: %dx%d, rotation %d, SPI 40MHz\n",
        (int)tft.width(),
        (int)tft.height(),
        (int)DisplayOrientation_current()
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
    // LVGL 8. Register the Arduino clock before creating timers.
    lv_tick_set_cb(lvMillis);

    lvDisplay = lv_display_create(
        DisplayConfig_width(), DisplayConfig_height());
    lv_display_set_flush_cb(lvDisplay, myDispFlush);
    lv_display_set_buffers(
        lvDisplay,
        lvBuf,
        nullptr,
        sizeof(lvBuf),
        LV_DISPLAY_RENDER_MODE_PARTIAL
    );
    scr = lv_scr_act();

    UiTheme::styleScreen(scr);

    // Construct only the tiny splash tree on the first-stage path. Everything else is deferred until after the
    // backlight has shown a clean initialized frame.
    UiBootSplashView_begin(scr);
    displayBootstrapReady = true;
    DEBUG_PRINTF(
        "[BOOT] Display bootstrap ready at %lums\n",
        (unsigned long)millis()
    );
}

static void refreshBootstrapFrame() {
    if (!UiBootSplashView_isVisible()) return;
    // Views constructed after the splash are newer LVGL siblings. Raise the splash before each refresh so
    // partially built screens can never leak through during startup.
    UiBootSplashView_raise();
    lv_timer_handler();
    lv_refr_now(nullptr);
}

void UiManager_finishBegin() {
    if (interfaceViewsReady) return;
    if (!displayBootstrapReady) UiManager_beginBootstrap();

    DEBUG_PRINTF("[UI] Building base views, heap %lu\n",
        (unsigned long)ESP.getFreeHeap());
    // The hardware touch controller is initialized by setup while the splash
    // is already visible. Register its LVGL input device only now.
    UiTouchInput_begin();
    DashboardClock_begin();
    UiBootSplashView_begin(scr);
    buildHeader();
    buildBottomDock();
    UiContextBarView_begin(scr);
    UiDashboardView_begin(scr);
    DashboardWidgetRuntime_begin(
        scr,
        handleDashboardBuilderAction,
        showDashboardBuilderNotice
    );
    UiRuntimeToastView_begin(scr);
    buildPage();
    refreshBootstrapFrame();

    UiMenuView_begin(scr);
    UiSettingsSplitView_begin(scr);
    refreshBootstrapFrame();

    // Heavy/live editor screens are constructed only when first opened. Menu touch actions are queued, so lazy
    // construction no longer happens inside LVGL's active touch callback.

    UiManager_updateBottomDock(BOTTOM_TELEMETRY);
    UiManager_setDashboardFocus(DASH_FOCUS_NONE);
    if (UiBootSplashView_isVisible()) {
        UiDashboardView_hide();
        UiBootSplashView_raise();
    } else {
        UiManager_showDashboard();
    }
    interfaceViewsReady = true;

    DEBUG_PRINTF("[SYSTEM] UiManager ready, heap %lu\n",
        (unsigned long)ESP.getFreeHeap());
    DEBUG_PRINTF(
        "[BOOT] Full UI ready at %lums\n",
        (unsigned long)millis()
    );

    lv_mem_monitor_t lvMemory;
    lv_mem_monitor(&lvMemory);
    DEBUG_PRINTF(
        "[UI] LVGL pool: %luK free, %u%% used, %u%% fragmented\n",
        (unsigned long)(lvMemory.free_size / 1024UL),
        lvMemory.used_pct,
        lvMemory.frag_pct
    );
}

void UiManager_begin() {
    UiManager_beginBootstrap();
    UiManager_finishBegin();
}

bool UiManager_restartDisplay(DisplayOrientation orientation) {
    if (!displayBootstrapReady || lvDisplay == nullptr ||
        orientation >= DISPLAY_ORIENTATION_COUNT) return false;

    lv_timer_handler();
    lv_refr_now(lvDisplay);
    if (displayTransactionActive) {
        tft.endWrite();
        displayTransactionActive = false;
    }

    lv_obj_t *previousScreen = lv_screen_active();
    lv_obj_t *nextScreen = lv_obj_create(nullptr);
    if (nextScreen == nullptr) return false;
    releaseBaseViews();
    // Several lazily-created views use asynchronous deletion. Process those
    // deletions before reconstructing objects at the new resolution.
    lv_timer_handler();
    lv_timer_handler();
    DisplayOrientation_applyRuntime(orientation);
    tft.setRotation((uint8_t)orientation);
    tft.fillScreen(0x0000);
    lv_display_set_resolution(
        lvDisplay,
        DisplayConfig_width(),
        DisplayConfig_height()
    );
    lv_screen_load(nextScreen);
    if (previousScreen != nullptr && previousScreen != nextScreen) {
        lv_obj_delete(previousScreen);
    }
    scr = nextScreen;
    UiTheme::styleScreen(scr);
    UiManager_finishBegin();
    lv_obj_update_layout(scr);
    lv_obj_invalidate(scr);
    lv_refr_now(lvDisplay);
    return true;
}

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

void UiManager_showReceiverMatch(
    const char *title,
    const char *message,
    const ReceiverMatchViewButton buttons[],
    uint8_t buttonCount
) {
    // Receiver matching takes priority over warnings and edit confirmations.
    UiConfirmDialogView_hide();
    ReceiverMatchView_begin(scr);
    ReceiverMatchView_show(title, message, buttons, buttonCount);
}

void UiManager_hideReceiverMatch() {
    ReceiverMatchView_hide();
}

bool UiManager_isReceiverMatchVisible() {
    return ReceiverMatchView_isVisible();
}

void UiManager_raiseReceiverMatch() {
    ReceiverMatchView_bringToFront();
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

void UiManager_setDashboardConfiguration(
    const DashboardConfig &configuration
) {
    UiDashboardView_setConfiguration(configuration);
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
    releaseTransientViews();
    setHeaderBackAvailable(false);
    setVisible(headerBar, false);
    showDashboardDock();
    UiBootSplashView_hide();
    UiDashboardView_show();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiMenuView_hide();
    UiValueEditorView_hide();
    DashboardWidgetRuntime_setSelectionCallback(nullptr);
    DashboardWidgetRuntime_setMoveCallback(nullptr);
    DashboardWidgetRuntime_destroy();
    UiChannelMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
}

void UiManager_showCustomDashboard(
    const DashboardLayoutSchema1 &layout,
    uint8_t dashboardIndex,
    const char *modelName,
    const char *modelDescription,
    ModelImageId modelImage,
    uint8_t activeModelIndex
) {
    UiManager_showDashboard();
    if (dashboardIndex == DASHBOARD_CLASSIC_PAGE_INDEX ||
        dashboardIndex >= layout.pageCount) return;
    UiDashboardView_hide();
    DashboardWidgetRuntime_setSelectionCallback(nullptr);
    DashboardWidgetRuntime_setMoveCallback(nullptr);
    DashboardLayoutSchema1 visibleLayout;
    visibleLayout.pages[0] = layout.pages[dashboardIndex];
    DashboardWidgetRuntime_setLayout(visibleLayout);
    if (!DashboardWidgetRuntime_setPage(0)) return;
    DashboardWidgetRuntime_show();

    DashboardDataContext context;
    DashboardDataSourceRuntime_capture(context);
    char timeText[16];
    char dateText[20];
    DashboardClock_format(
        timeText, sizeof(timeText), dateText, sizeof(dateText));
    DashboardWidgetRuntimeSnapshot snapshot;
    snapshot.data = &context;
    snapshot.modelName = modelName;
    snapshot.modelDescription = modelDescription;
    snapshot.modelImage = ModelImageCatalog_image(modelImage);
    snapshot.modelIndex = activeModelIndex;
    snapshot.timeText = timeText;
    snapshot.dateText = dateText;
    DashboardWidgetRuntime_update(snapshot);
}

void UiManager_showDashboardBuilderPreview(
    const DashboardLayoutSchema1 &layout,
    uint8_t dashboardIndex,
    const char *modelName,
    const char *modelDescription,
    ModelImageId modelImage,
    uint8_t activeModelIndex,
    uint8_t selectedWidget,
    bool addAvailable,
    bool removeAvailable,
    bool functionAvailable,
    bool sizeAvailable
) {
    UiManager_showDashboard();
    setBottomDockEnabled(false);
    UiDashboardView_hide();
    showSubscreenHeader("DASH EDIT");
    const uint8_t validIndex = dashboardIndex < layout.pageCount
        ? dashboardIndex : DASHBOARD_CLASSIC_PAGE_INDEX;
    DashboardWidgetRuntime_setSelectionCallback(
        handleDashboardBuilderSelection);
    DashboardLayoutSchema1 previewLayout;
    previewLayout.pages[0] = layout.pages[validIndex];
    DashboardWidgetRuntime_setLayout(previewLayout);
    DashboardWidgetRuntime_setPage(0);
    DashboardWidgetRuntime_show();
    DashboardWidgetRuntime_setFocusedWidget(selectedWidget);

    DashboardDataContext context;
    DashboardDataSourceRuntime_capture(context);
    char timeText[16];
    char dateText[20];
    DashboardClock_format(
        timeText, sizeof(timeText), dateText, sizeof(dateText));
    DashboardWidgetRuntimeSnapshot snapshot;
    snapshot.data = &context;
    snapshot.modelName = modelName;
    snapshot.modelDescription = modelDescription;
    snapshot.modelImage = ModelImageCatalog_image(modelImage);
    snapshot.modelIndex = activeModelIndex;
    snapshot.timeText = timeText;
    snapshot.dateText = dateText;
    DashboardWidgetRuntime_update(snapshot);
    UiContextBarView_showDashboardBuilder(
        addAvailable,
        removeAvailable,
        functionAvailable,
        sizeAvailable
    );
}

bool UiManager_handleDashboardBuilderNavigation(
    bool left,
    bool right,
    bool up,
    bool down,
    bool select
) {
    return DashboardWidgetRuntime_handleNavigation(
        left, right, up, down, select);
}

void UiManager_showSettingsDrawer(
    const char *const categories[],
    int categoryCount,
    int selectedCategory
) {
    const bool animate = !UiSettingsSplitView_isDrawerVisible();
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
    releaseTransientViews();
    showSubscreenHeader("SETTINGS");
    showContextDock(false);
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
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();

    if (pageLbl != nullptr) {
        // Pages are rendered only by the UI task. Keeping this reusable buffer
        // off the loop-task stack leaves more headroom for deep settings views.
        static char themedText[768];
        UiTheme::formatRecolorText(text, themedText, sizeof(themedText));
        lv_label_set_text_static(pageLbl, themedText);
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
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiAboutView_begin(scr);
    UiAboutView_show(selectedAction);
}

void UiManager_showModelGarage(
    const char *const labels[],
    int modelCount,
    int selectedIndex,
    int activeIndex,
    const char *description,
    ModelImageId imageId,
    const char *status,
    bool createAvailable,
    bool copyAvailable,
    bool pasteAvailable,
    bool deleteAvailable
) {
    hideStandaloneViews();
    showSubscreenHeader("MODEL SELECT");
    dashboardDockMode = false;
    contextSaveVisible = false;
    contextDoneVisible = false;
    if (bottomDock != nullptr) lv_obj_add_flag(bottomDock, LV_OBJ_FLAG_HIDDEN);
    // Build the garage before its overlapping action bar.
    UiModelGarageView_begin(scr);
    UiContextBarView_showModelSelect(
        createAvailable,
        copyAvailable,
        pasteAvailable,
        deleteAvailable
    );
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
    UiModelGarageView_show(
        labels,
        modelCount,
        selectedIndex,
        activeIndex,
        description,
        imageId,
        status
    );
}

void UiManager_showTwoColumnPage(
    const char *title,
    const char *leftTitle,
    const char *leftText,
    const char *rightTitle,
    const char *rightText
) {
    if (UiTwoColumnPageView_isVisible()) {
        showSubscreenHeader(title);
        UiTwoColumnPageView_show(
            leftTitle, leftText, rightTitle, rightText);
        return;
    }
    hideStandaloneViews();
    releaseTransientViews();
    showSubscreenHeader(title);
    showContextDock(false);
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
    UiTwoColumnPageView_begin(scr);
    UiTwoColumnPageView_show(
        leftTitle, leftText, rightTitle, rightText);
}

void UiManager_showRuntimeToast(const char *title, const char *detail) {
    UiRuntimeToastView_show(title, detail);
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
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiModelSetupView_begin(scr);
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
    uint8_t maximumLength,
    bool selectAll
) {
    hideStandaloneViews();
    showSubscreenHeader(
        fieldName != nullptr && strcmp(fieldName, "VEHICLE DESCRIPTION") == 0
            ? "VEHICLE DESCRIPTION"
            : "RENAME MODEL"
    );
    showContextDock(false);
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
    UiModelRenameView_begin(scr);
    UiModelRenameView_show(
        modelIndex,
        fieldName,
        name,
        cursor,
        maximumLength,
        selectAll
    );
}

void UiManager_showTextKeyboard(
    const char *title,
    const char *context,
    const char *fieldName,
    const char *text,
    uint8_t cursor,
    uint8_t maximumLength,
    bool passwordMode,
    bool revealPassword
) {
    hideStandaloneViews();
    showSubscreenHeader(title != nullptr ? title : "TEXT ENTRY");
    showContextDock(false);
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
    UiModelRenameView_begin(scr);
    UiModelRenameView_showText(
        context,
        fieldName,
        text,
        cursor,
        maximumLength,
        passwordMode,
        revealPassword,
        false
    );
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
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiCurveEditorView_begin(scr);
    UiCurveEditorView_show(curve, reverseCurve, selectedIndex);
}

void UiManager_showDrExpoEditor(
    const ModelConfig &model,
    int channelIndex,
    bool editingRate,
    bool positiveSide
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
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiExpoEditorView_begin(scr);
    UiExpoEditorView_show(model, channelIndex, editingRate, positiveSide);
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
    releaseTransientViews();
    showSubscreenHeader(title);
    showContextDock(false);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiMenuView_showWithDropdowns(
        title, subtitle, items, itemCount, selectedIndex, footer, nullptr, 0);
}

void UiManager_showTabbedMenu(
    const char *title,
    const char *const tabs[],
    int tabCount,
    int selectedTab,
    int activeTab,
    const char *const items[],
    int itemCount,
    int selectedItem,
    const char *footer
) {
    hideStandaloneViews(false, AuxiliaryView::TabbedMenu);
    releaseTransientViews();
    showSubscreenHeader(title);
    showContextDock(false);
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
    UiTabbedMenuView_begin(scr);
    UiTabbedMenuView_show(
        tabs, tabCount, selectedTab, activeTab,
        items, itemCount, selectedItem, footer
    );
}

void UiManager_showMenuListWithControls(
    const char *title,
    const char *subtitle,
    const char *const items[],
    int itemCount,
    int selectedIndex,
    const char *footer,
    const UiInlineDropdownSpec dropdowns[],
    int dropdownCount,
    const UiInlineSliderSpec sliders[],
    int sliderCount
) {
    hideStandaloneViews();
    releaseTransientViews();
    showSubscreenHeader(title);
    showContextDock(false);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiMenuView_showWithControls(
        title, subtitle, items, itemCount, selectedIndex, footer,
        dropdowns, dropdownCount, sliders, sliderCount);
}

void UiManager_showChannelToggles(
    const char *title,
    const char *const labels[],
    const bool values[],
    int selectedChannel
) {
    hideStandaloneViews(false, AuxiliaryView::ChannelToggle);
    releaseTransientViews();
    showSubscreenHeader(title);
    showContextDock(false);
    UiChannelToggleView_begin(scr);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiChannelToggleView_show(labels, values, selectedChannel);
}

void UiManager_showTelemetryOverview(const TelemetryState &telemetry) {
    if (
        UiTelemetryOverviewView_isVisible() &&
        !UiTelemetryOverviewView_isShowingSession() &&
        !UiTelemetryOverviewView_isShowingSpeedRun() &&
        !UiTelemetryOverviewView_isShowingLapTimer()
    ) {
        UiTelemetryOverviewView_show(telemetry);
        return;
    }
    if (!UiTelemetryOverviewView_isVisible()) hideStandaloneViews();
    showSubscreenHeader("TELEMETRY");
    showContextDock(false);
    UiTelemetryOverviewView_begin(scr);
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
    UiTelemetryOverviewView_show(telemetry);
}

void UiManager_showTelemetrySession(const TelemetrySessionSnapshot &session) {
    if (
        UiTelemetryOverviewView_isVisible() &&
        UiTelemetryOverviewView_isShowingSession()
    ) {
        UiTelemetryOverviewView_showSession(session);
        return;
    }
    if (!UiTelemetryOverviewView_isVisible()) hideStandaloneViews();
    showSubscreenHeader("SESSION LOG");
    showContextDock(false);
    UiTelemetryOverviewView_begin(scr);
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
    UiTelemetryOverviewView_showSession(session);
}

void UiManager_showTelemetrySpeedRun(
    const TelemetryState &telemetry,
    const TelemetrySessionSnapshot &session
) {
    if (
        UiTelemetryOverviewView_isVisible() &&
        UiTelemetryOverviewView_isShowingSpeedRun()
    ) {
        UiTelemetryOverviewView_showSpeedRun(telemetry, session);
        return;
    }
    if (!UiTelemetryOverviewView_isVisible()) hideStandaloneViews();
    showSubscreenHeader("GPS SPEED RUN");
    showContextDock(false);
    UiTelemetryOverviewView_begin(scr);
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
    UiTelemetryOverviewView_showSpeedRun(telemetry, session);
}

void UiManager_showTelemetryLapTimer(
    const GpsLapTimerSnapshot &snapshot
) {
    if (
        UiTelemetryOverviewView_isVisible() &&
        UiTelemetryOverviewView_isShowingLapTimer()
    ) {
        UiTelemetryOverviewView_showLapTimer(snapshot);
        return;
    }
    if (!UiTelemetryOverviewView_isVisible()) hideStandaloneViews();
    showSubscreenHeader("GPS LAP TIMER");
    showContextDock(false);
    UiTelemetryOverviewView_begin(scr);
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
    UiTelemetryOverviewView_showLapTimer(snapshot);
}

void UiManager_showMenuListWithDropdowns(
    const char *title,
    const char *subtitle,
    const char *const items[],
    int itemCount,
    int selectedIndex,
    const char *footer,
    const UiInlineDropdownSpec dropdowns[],
    int dropdownCount
) {
    UiManager_showMenuListWithControls(
        title, subtitle, items, itemCount, selectedIndex, footer,
        dropdowns, dropdownCount, nullptr, 0);
}

void UiManager_showTabbedMenuWithControls(
    const char *title,
    const char *const tabs[],
    int tabCount,
    int selectedTab,
    int activeTab,
    const char *const items[],
    int itemCount,
    int selectedItem,
    const char *footer,
    const UiInlineDropdownSpec dropdowns[],
    int dropdownCount,
    const UiInlineSliderSpec sliders[],
    int sliderCount
) {
    hideStandaloneViews(false, AuxiliaryView::TabbedMenu);
    releaseTransientViews();
    showSubscreenHeader(title);
    showContextDock(false);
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
    UiTabbedMenuView_begin(scr);
    UiTabbedMenuView_showWithControls(
        tabs, tabCount, selectedTab, activeTab,
        items, itemCount, selectedItem, footer,
        dropdowns, dropdownCount, sliders, sliderCount);
}

void UiManager_showTabbedMenuWithDropdowns(
    const char *title,
    const char *const tabs[],
    int tabCount,
    int selectedTab,
    int activeTab,
    const char *const items[],
    int itemCount,
    int selectedItem,
    const char *footer,
    const UiInlineDropdownSpec dropdowns[],
    int dropdownCount
) {
    UiManager_showTabbedMenuWithControls(
        title, tabs, tabCount, selectedTab, activeTab,
        items, itemCount, selectedItem, footer,
        dropdowns, dropdownCount, nullptr, 0);
}

void UiManager_showFirmwareUpdate(
    const SourceTxUpdateSnapshot &snapshot,
    int selectedAction
) {
    // Keep the updater mounted between state refreshes to avoid full-panel flashes.
    hideStandaloneViews(true);
    showSubscreenHeader("SOFTWARE UPDATE");
    showContextDock(false);
    FirmwareUpdateView_begin(scr);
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
    FirmwareUpdateView_showFlow(snapshot, selectedAction);
}

void UiManager_showChoiceConfirmation(
    const char *title,
    const char *message,
    const char *confirmText,
    const char *cancelText,
    bool confirmSuccess,
    bool confirmDanger,
    bool cancelDanger
) {
    UiConfirmDialogView_begin(scr);
    UiConfirmDialogView_showChoices(
        title,
        message,
        confirmText,
        cancelText,
        confirmSuccess,
        confirmDanger,
        cancelDanger
    );
}

void UiManager_showActionDialog(
    const char *title,
    const char *message,
    const UiConfirmDialogAction actions[],
    uint8_t actionCount,
    uint8_t selectedAction
) {
    UiConfirmDialogView_begin(scr);
    UiConfirmDialogView_showActionList(
        title, message, actions, actionCount, selectedAction);
}

void UiManager_showStatusDialog(
    const char *title,
    const char *message,
    int progressPercent
) {
    UiConfirmDialogView_begin(scr);
    UiConfirmDialogView_showStatus(title, message, progressPercent);
}

void UiManager_updateMenuItemText(int itemIndex, const char *text) {
    UiMenuView_updateItemText(itemIndex, text);
}

void UiManager_updateTabbedMenuItemText(int itemIndex, const char *text) {
    UiTabbedMenuView_updateItemText(itemIndex, text);
}

void UiManager_showCardGrid(
    const char *title,
    const char *const items[],
    int itemCount,
    int selectedIndex
) {
    hideStandaloneViews(false, AuxiliaryView::CardGrid);
    releaseTransientViews();
    showSubscreenHeader(title);
    showContextDock(false);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiMenuView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiCardGridView_begin(scr);
    UiCardGridView_show(title, items, itemCount, selectedIndex);
}

void UiManager_showThemeSettings(
    UiThemeMode mode,
    UiAccentColor accent,
    int selectedRow
) {
    hideStandaloneViews(false, AuxiliaryView::ThemeSettings);
    releaseTransientViews();
    showSubscreenHeader("THEME SETTINGS");
    showContextDock(false);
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
    UiThemeSettingsView_begin(scr);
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

void UiManager_showValueEditor(
    const char *title,
    const char *unit,
    int value,
    int minValue,
    int maxValue,
    int step,
    const char *label,
    UiScreen returnScreen
) {
    (void)minValue;
    (void)maxValue;
    (void)step;
    (void)returnScreen;
    static char valueText[32];
    snprintf(valueText, sizeof(valueText), "%d %s", value, unit ? unit : "");
    UiValueEditorField field = {label, valueText, value, true};
    static const UiValueEditorActions actions = {"-", "DONE", "+"};
    UiManager_showValueEditor(title, unit, &field, 1, 0, actions);
}

void UiManager_showInputMap(
    int channelIndex,
    int selectedField,
    bool channelFocused,
    const char *sourceOptions,
    int selectedSource,
    const char *functionOptions,
    int selectedFunction,
    const char *secondaryOptions,
    int selectedSecondary,
    bool sourceAssigned,
    bool showSecondary,
    bool canCalibrate,
    bool canRunWizard
) {
    hideStandaloneViews();
    showSubscreenHeader("CHANNEL MAP");
    showContextDock(false);
    UiInputMapView_begin(scr);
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
    UiChannelEditorView_hide();
    UiInputMapView_show(
        channelIndex,
        selectedField,
        channelFocused,
        sourceOptions,
        selectedSource,
        functionOptions,
        selectedFunction,
        secondaryOptions,
        selectedSecondary,
        sourceAssigned,
        showSecondary,
        canCalibrate,
        canRunWizard
    );
}

void UiManager_updateValueEditorField(int fieldIndex, const char *value) {
    UiValueEditorView_updateFieldValue(fieldIndex, value);
}

void UiManager_updateValueEditorMeter(int fieldIndex, int meterValue) {
    UiValueEditorView_updateFieldMeter(fieldIndex, meterValue);
}

void UiManager_updateValueEditorContext(const char *context) {
    UiValueEditorView_updateContext(context);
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
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiChannelMonitorView_show(bank);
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
    releaseTransientViews();
    // Keep the parameter list and its header mounted behind the guarded command card. Commands now feel like
    // modal notifications instead of navigating to an unrelated full-screen page.
    showContextDock(false);
    UiCrsfCommandView_begin(scr);
    UiDashboardView_hide();
    setVisible(pageCont, false);
    UiCardGridView_hide();
    UiValueEditorView_hide();
    UiChannelMonitorView_hide();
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

void UiManager_showTabbedChannelEditor(
    const char *title,
    int channelIndex,
    bool channelFocused,
    const char *const tabs[],
    int tabCount,
    int selectedTab,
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
    UiServoView_hide();
    UiOutputTestSafetyView_hide();
    UiCrsfCommandView_hide();
    UiPreflightView_hide();
    UiChannelEditorView_showTabbed(
        channelIndex, channelFocused, tabs, tabCount, selectedTab,
        fields, fieldCount, selectedField, actions);
}

void UiManager_updateChannelEditorLive(int outputPercent) {
    UiChannelEditorView_updateLive(outputPercent);
}

void UiManager_showCrsfFolderDialog(
    const char *title,
    const UiCrsfParameterDialogRow rows[],
    int rowCount,
    int selectedRow
) {
    UiCrsfParameterDialogView_begin(scr);
    UiCrsfParameterDialogView_showFolder(
        title, rows, rowCount, selectedRow);
}

void UiManager_showCrsfValueDialog(
    const char *title,
    const char *context,
    const char *value,
    bool editable
) {
    UiCrsfParameterDialogView_begin(scr);
    UiCrsfParameterDialogView_showValue(
        title, context, value, editable);
}

bool UiManager_isCrsfCommandActionHeld() {
    return UiCrsfCommandView_isActionHeld();
}

bool UiManager_consumeCrsfCommandCancelRequest() {
    return UiCrsfCommandView_consumeCancelRequested();
}

void UiManager_setItemActivateCallback(UiManager_ItemActivateFn callback) {
    itemActivateCallback = callback;
    UiContextBarView_setActivateCallback(callback);
    UiConfirmDialogView_setActivateCallback(callback);
    ReceiverMatchView_setActivateCallback(callback);
    UiMenuView_setActivateCallback(callback);
    UiTabbedMenuView_setActivateCallback(callback);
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
    UiCurveEditorView_setActivateCallback(callback);
    UiExpoEditorView_setActivateCallback(callback);
    UiSettingsSplitView_setActivateCallback(callback);
    UiTelemetryOverviewView_setActivateCallback(callback);
    UiCrsfParameterDialogView_setActivateCallback(callback);
    UiChannelEditorView_setActivateCallback(callback);
    UiChannelToggleView_setActivateCallback(callback);
    UiInputMapView_setActivateCallback(callback);
    FirmwareUpdateView_setActivateCallback(callback);
}

void UiManager_setItemFocusCallback(UiManager_ItemFocusFn callback) {
    itemFocusCallback = callback;
    UiMenuView_setFocusCallback(callback);
    UiTabbedMenuView_setFocusCallback(callback);
    UiCardGridView_setFocusCallback(callback);
    UiDashboardView_setFocusCallback(callback);
    UiThemeSettingsView_setFocusCallback(callback);
    UiAboutView_setFocusCallback(callback);
    UiValueEditorView_setFocusCallback(callback);
    UiModelGarageView_setFocusCallback(callback);
    UiModelSetupView_setFocusCallback(callback);
    UiCurveEditorView_setFocusCallback(callback);
    UiSettingsSplitView_setFocusCallback(callback);
    UiChannelEditorView_setFocusCallback(callback);
    UiChannelToggleView_setFocusCallback(callback);
    UiInputMapView_setFocusCallback(callback);
}

void UiManager_update() {
    UiRuntimeUpdater_update(scr, voltLbl);
}
