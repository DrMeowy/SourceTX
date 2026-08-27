#include "DashboardWidgetRuntime.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "DisplayConfig.h"
#include "DashboardClassicWidgetView.h"
#include "UiTheme.h"

LV_FONT_DECLARE(lv_font_montserrat_10);
LV_FONT_DECLARE(lv_font_montserrat_12);
LV_FONT_DECLARE(lv_font_montserrat_14);

namespace {

constexpr uint8_t NO_PENDING_PAGE = 0xFF;

struct RuntimeWidget {
    const DashboardWidget *configuration = nullptr;
    uint8_t pageIndex = 0;
    lv_obj_t *panel = nullptr;
    lv_obj_t *title = nullptr;
    lv_obj_t *value = nullptr;
    lv_obj_t *unit = nullptr;
    lv_obj_t *state = nullptr;
    lv_obj_t *meter = nullptr;
    lv_obj_t *neutralMarker = nullptr;
    lv_obj_t *image = nullptr;
    lv_obj_t *channelBars[12] = {};
    lv_obj_t *auxLabels[6] = {};
    lv_obj_t *auxBars[5] = {};
    uint32_t nextRefreshAtMs = 0;
    bool snapshotReady = false;
    DashboardDataAvailability availability = DASHBOARD_DATA_UNSUPPORTED;
    uint8_t attention = 0xFF;
    int32_t numericValue = INT32_MIN;
    int16_t channelValues[12] = {};
    bool channelConfigured[12] = {};
    int16_t auxValues[5] = {};
    const lv_image_dsc_t *imageSource = nullptr;
    char valueText[20] = {0};
    char unitText[8] = {0};
    char stateText[32] = {0};
    char auxText[6][20] = {};
};

typedef bool (*BuildFn)(RuntimeWidget &widget, lv_obj_t *parent, uint8_t index);
typedef void (*UpdateFn)(
    RuntimeWidget &widget,
    const DashboardWidgetRuntimeSnapshot &snapshot
);
typedef int (*ActionFn)(const RuntimeWidget &widget);
typedef void (*CleanupFn)(RuntimeWidget &widget);

struct RuntimeHandler {
    BuildFn build = nullptr;
    UpdateFn update = nullptr;
    ActionFn action = nullptr;
    CleanupFn cleanup = nullptr;
};

lv_obj_t *owner = nullptr;
lv_obj_t *root = nullptr;
lv_obj_t *pageHost = nullptr;
lv_obj_t *pageIndicator = nullptr;
DashboardWidgetRuntime_ActivateFn activateCallback = nullptr;
DashboardWidgetRuntime_NoticeFn noticeCallback = nullptr;
DashboardWidgetRuntime_SelectFn selectCallback = nullptr;
DashboardWidgetRuntime_MoveFn moveCallback = nullptr;
DashboardLayoutSchema1 activeLayout;
DashboardPage presentationPage;
bool layoutReady = false;
uint8_t activePage = 0;
int8_t focusedWidget = -1;
RuntimeWidget runtimeWidgets[DASHBOARD_MAX_WIDGETS_PER_PAGE];
uint8_t runtimeWidgetCount = 0;
uint8_t pendingPage = NO_PENDING_PAGE;
bool pageChangeScheduled = false;
bool dragActive = false;
uint8_t dragWidget = 0;
lv_point_t dragStartPoint = {0, 0};
int16_t dragStartX = 0;
int16_t dragStartY = 0;
bool moveScheduled = false;
uint8_t pendingMoveWidget = 0;
uint8_t pendingMoveX = 0;
uint8_t pendingMoveY = 0;

void applyPendingPage(void *);
void applyPendingMove(void *);
void handlePageGesture(lv_event_t *event);
void handleWidgetEvent(lv_event_t *event);

int gridX(uint16_t value) {
    if (DisplayConfig_isPortrait()) {
        return (int)value * DASHBOARD_GRID_CELL_SIZE_PX;
    }
    return ((int)value * DisplayConfig_width()) / DASHBOARD_GRID_COLUMNS;
}

int dashboardHeight() {
    return DisplayConfig_isPortrait() ? DisplayConfig_contentHeight() :
        DASHBOARD_GRID_ROWS * DASHBOARD_GRID_CELL_SIZE_PX;
}

int gridY(uint16_t value) {
    if (DisplayConfig_isPortrait()) {
        return (int)value * DASHBOARD_GRID_CELL_SIZE_PX;
    }
    return ((int)value * dashboardHeight()) / DASHBOARD_GRID_ROWS;
}

uint8_t presentationColumns() {
    return DisplayConfig_isPortrait()
        ? (uint8_t)(DisplayConfig_width() / DASHBOARD_GRID_CELL_SIZE_PX)
        : DASHBOARD_GRID_COLUMNS;
}

uint8_t presentationRows() {
    return DisplayConfig_isPortrait()
        ? (uint8_t)(dashboardHeight() / DASHBOARD_GRID_CELL_SIZE_PX)
        : DASHBOARD_GRID_ROWS;
}

uint8_t pixelToGridX(int value) {
    if (DisplayConfig_isPortrait()) {
        return (uint8_t)constrain(
            (value + DASHBOARD_GRID_CELL_SIZE_PX / 2) /
                DASHBOARD_GRID_CELL_SIZE_PX,
            0,
            presentationColumns()
        );
    }
    const int converted =
        (value * DASHBOARD_GRID_COLUMNS + DisplayConfig_width() / 2) /
        DisplayConfig_width();
    return (uint8_t)constrain(converted, 0, DASHBOARD_GRID_COLUMNS);
}

uint8_t pixelToGridY(int value) {
    if (DisplayConfig_isPortrait()) {
        return (uint8_t)constrain(
            (value + DASHBOARD_GRID_CELL_SIZE_PX / 2) /
                DASHBOARD_GRID_CELL_SIZE_PX,
            0,
            presentationRows()
        );
    }
    const int converted =
        (value * DASHBOARD_GRID_ROWS + dashboardHeight() / 2) /
        dashboardHeight();
    return (uint8_t)constrain(converted, 0, DASHBOARD_GRID_ROWS);
}

bool geometryBefore(
    const DashboardWidget &left,
    const DashboardWidget &right
) {
    if (left.focusOrder != right.focusOrder) {
        return left.focusOrder < right.focusOrder;
    }
    if (left.y != right.y) return left.y < right.y;
    if (left.x != right.x) return left.x < right.x;
    return left.id < right.id;
}

bool portraitOverlap(
    const DashboardWidget &candidate,
    const DashboardWidget &placed,
    uint8_t gap
) {
    return candidate.x < placed.x + placed.width + gap &&
        candidate.x + candidate.width + gap > placed.x &&
        candidate.y < placed.y + placed.height + gap &&
        candidate.y + candidate.height + gap > placed.y;
}

void portraitWidgetSize(DashboardWidget &widget, bool expanded) {
    const uint8_t maximumWidth = presentationColumns() - 8;
    if (widget.width > maximumWidth) widget.width = maximumWidth;
    if (!expanded) return;

    if (widget.type == DASHBOARD_WIDGET_MODEL &&
        widget.width >= 60 && widget.height >= 100) {
        if (widget.width < 69) widget.width++;
        widget.height = 135;
    } else if ((widget.type == DASHBOARD_WIDGET_BATTERY_SUMMARY ||
                widget.type == DASHBOARD_WIDGET_SIGNAL_SUMMARY ||
                widget.type == DASHBOARD_WIDGET_RF_SUMMARY) &&
               widget.height >= 55) {
        widget.height = (uint8_t)constrain((int)widget.height + 6, 1, 135);
    } else if (widget.type == DASHBOARD_WIDGET_CHANNEL_MONITOR &&
               widget.height >= 50) {
        widget.height = (uint8_t)constrain((int)widget.height + 4, 1, 135);
    } else if (widget.height <= 35) {
        widget.height = (uint8_t)constrain((int)widget.height + 2, 1, 135);
    }
}

bool placePortraitWidget(
    DashboardPage &page,
    uint8_t index,
    const bool placed[],
    uint8_t marginX,
    uint8_t marginY,
    uint8_t gap
) {
    DashboardWidget &candidate = page.widgets[index];
    const uint8_t columns = presentationColumns();
    const uint8_t rows = presentationRows();
    if (candidate.width + marginX * 2 > columns ||
        candidate.height + marginY * 2 > rows) return false;

    const uint8_t maximumX = columns - marginX - candidate.width;
    const uint8_t maximumY = rows - marginY - candidate.height;
    for (uint16_t y = marginY; y <= maximumY; y++) {
        for (uint16_t x = marginX; x <= maximumX; x++) {
            candidate.x = (uint8_t)x;
            candidate.y = (uint8_t)y;
            bool available = true;
            for (uint8_t other = 0; other < page.widgetCount; other++) {
                if (!placed[other] || other == index) continue;
                if (portraitOverlap(candidate, page.widgets[other], gap)) {
                    available = false;
                    break;
                }
            }
            if (available) return true;
        }
    }
    return false;
}

bool packPortraitPage(
    const DashboardPage &source,
    DashboardPage &result,
    bool expanded,
    bool largestFirst,
    uint8_t marginX,
    uint8_t marginY,
    uint8_t gap
) {
    result = source;
    uint8_t order[DASHBOARD_MAX_WIDGETS_PER_PAGE] = {};
    bool placed[DASHBOARD_MAX_WIDGETS_PER_PAGE] = {};
    for (uint8_t index = 0; index < result.widgetCount; index++) {
        order[index] = index;
        portraitWidgetSize(result.widgets[index], expanded);
    }
    for (uint8_t left = 0; left < result.widgetCount; left++) {
        for (uint8_t right = left + 1; right < result.widgetCount; right++) {
            const DashboardWidget &a = result.widgets[order[left]];
            const DashboardWidget &b = result.widgets[order[right]];
            const uint32_t areaA = (uint32_t)a.width * a.height;
            const uint32_t areaB = (uint32_t)b.width * b.height;
            const bool swap = largestFirst
                ? areaB > areaA
                : geometryBefore(b, a);
            if (swap) {
                const uint8_t temporary = order[left];
                order[left] = order[right];
                order[right] = temporary;
            }
        }
    }
    for (uint8_t position = 0; position < result.widgetCount; position++) {
        const uint8_t index = order[position];
        if (!placePortraitWidget(
                result, index, placed, marginX, marginY, gap)) return false;
        placed[index] = true;
    }
    return true;
}

void preparePresentationPage(const DashboardPage &source) {
    if (!DisplayConfig_isPortrait()) {
        presentationPage = source;
        return;
    }
    if (packPortraitPage(source, presentationPage, true, false, 4, 2, 3)) {
        return;
    }
    if (packPortraitPage(source, presentationPage, false, false, 3, 2, 2)) {
        return;
    }
    if (packPortraitPage(source, presentationPage, false, true, 2, 1, 1)) {
        return;
    }
    presentationPage = source;
    for (uint8_t index = 0; index < presentationPage.widgetCount; index++) {
        DashboardWidget &widget = presentationPage.widgets[index];
        widget.x = (uint8_t)((uint16_t)widget.x *
            presentationColumns() / DASHBOARD_GRID_COLUMNS);
        widget.width = (uint8_t)((uint16_t)widget.width *
            presentationColumns() / DASHBOARD_GRID_COLUMNS);
        if (widget.width == 0) widget.width = 1;
    }
}

bool copyIfChanged(char *stored, size_t capacity, const char *next) {
    if (stored == nullptr || capacity == 0) return false;
    if (next == nullptr) next = "";
    const size_t copyLength = strnlen(next, capacity - 1);
    if (stored[copyLength] == '\0' &&
        strncmp(stored, next, copyLength) == 0) return false;
    memcpy(stored, next, copyLength);
    stored[copyLength] = '\0';
    return true;
}

void setLabelIfChanged(
    lv_obj_t *label,
    char *stored,
    size_t capacity,
    const char *next
) {
    if (copyIfChanged(stored, capacity, next) && label != nullptr) {
        lv_label_set_text(label, stored);
    }
}

uint8_t percentFromState(const char *state) {
    if (state == nullptr || state[0] < '0' || state[0] > '9') return 0;
    unsigned value = 0;
    for (const char *cursor = state;
         *cursor >= '0' && *cursor <= '9'; cursor++) {
        value = value * 10U + (unsigned)(*cursor - '0');
        if (value >= 100U) return 100;
    }
    return (uint8_t)value;
}

const char *actionLabel(DashboardActionType action) {
    switch (action) {
        case DASHBOARD_ACTION_MODEL_SELECT: return "MODEL";
        case DASHBOARD_ACTION_TRIM: return "TRIM";
        case DASHBOARD_ACTION_SERVO_VIEW: return "SERVO";
        case DASHBOARD_ACTION_RATE_EXPO: return "RATE / EXPO";
        case DASHBOARD_ACTION_MIXERS: return "MIXERS";
        case DASHBOARD_ACTION_CHANNEL_MONITOR: return "CHANNELS";
        case DASHBOARD_ACTION_TELEMETRY: return "TELEMETRY";
        case DASHBOARD_ACTION_SPEED_RUN: return "SPEED RUN";
        case DASHBOARD_ACTION_LAP_TIMER: return "LAP TIMER";
        case DASHBOARD_ACTION_TIMERS: return "TIMERS";
        case DASHBOARD_ACTION_RECEIVER: return "RECEIVER";
        case DASHBOARD_ACTION_SETTINGS: return "SETTINGS";
        case DASHBOARD_ACTION_TIMER_1: return "TIMER 1";
        case DASHBOARD_ACTION_TIMER_2: return "TIMER 2";
        case DASHBOARD_ACTION_RX_POWER: return "RX POWER";
        case DASHBOARD_ACTION_ENDPOINTS: return "ENDPOINTS";
        case DASHBOARD_ACTION_THROTTLE_HOLD: return "THROTTLE HOLD";
        case DASHBOARD_ACTION_DRIVE_MODES: return "DRIVE MODES";
        case DASHBOARD_ACTION_ABS: return "BRAKE ABS";
        case DASHBOARD_ACTION_4WS: return "4WS";
        case DASHBOARD_ACTION_FAILSAFE: return "FAILSAFE";
        case DASHBOARD_ACTION_CONTROL_ASSIGNMENTS: return "CONTROLS";
        case DASHBOARD_ACTION_TELEMETRY_SENSORS: return "SENSORS";
        case DASHBOARD_ACTION_TELEMETRY_ALERTS: return "ALERTS";
        case DASHBOARD_ACTION_CONTROL_SETUP: return "CONTROL SETUP";
        case DASHBOARD_ACTION_HOME_EDITOR: return "HOME EDITOR";
        case DASHBOARD_ACTION_TX_POWER: return "TX BATTERY";
        case DASHBOARD_ACTION_NONE:
        default: return "SHORTCUT";
    }
}

const char *defaultTitle(const DashboardWidget &configuration) {
    if (configuration.title[0] != '\0') return configuration.title;
    const DashboardDataSourceDefinition *source =
        DashboardDataSource_definition(configuration.source);
    if (source != nullptr && configuration.source != DASHBOARD_SOURCE_NONE) {
        return source->label;
    }
    const DashboardWidgetDefinition *widget =
        DashboardWidget_definition(configuration.type);
    return widget != nullptr ? widget->label : "WIDGET";
}

void stylePanel(RuntimeWidget &widget, bool selected) {
    if (widget.panel == nullptr || widget.configuration == nullptr) return;
    DashboardClassicWidget_styleCard(widget.panel, selected);
    if (selected) return;
    if (widget.configuration->style == DASHBOARD_STYLE_ACCENT) {
        lv_obj_set_style_border_color(widget.panel, UiTheme::accent(), 0);
        lv_obj_set_style_border_width(widget.panel, 2, 0);
    } else if (widget.configuration->style == DASHBOARD_STYLE_WARNING) {
        lv_obj_set_style_border_color(widget.panel, UiTheme::warning(), 0);
        lv_obj_set_style_border_width(widget.panel, 2, 0);
    }
}

void styleAvailability(
    RuntimeWidget &widget,
    DashboardDataAvailability availability
) {
    if (widget.value == nullptr || widget.state == nullptr) return;
    const bool available = availability == DASHBOARD_DATA_AVAILABLE;
    lv_obj_set_style_text_color(widget.value,
        available ? UiTheme::text() : UiTheme::muted(), 0);
    lv_obj_set_style_text_color(widget.state, UiTheme::muted(), 0);
}

uint8_t sampleAttention(
    const RuntimeWidget &widget,
    const DashboardDataSample &sample
) {
    if (sample.availability != DASHBOARD_DATA_AVAILABLE) return 0;
    if (strcmp(sample.stateText, "CRITICAL") == 0 ||
        strcmp(sample.valueText, "CUT ACTIVE") == 0) return 2;
    if (strcmp(sample.stateText, "LOW") == 0 ||
        strcmp(sample.stateText, "HIGH") == 0 ||
        (widget.configuration != nullptr &&
         widget.configuration->source == DASHBOARD_SOURCE_THROTTLE_HOLD &&
         strcmp(sample.valueText, "ACTIVE") == 0)) return 1;
    return 0;
}

void styleAttention(RuntimeWidget &widget, uint8_t attention) {
    if (widget.availability != DASHBOARD_DATA_AVAILABLE) {
        if (widget.value != nullptr) {
            lv_obj_set_style_text_color(widget.value, UiTheme::muted(), 0);
        }
        if (widget.state != nullptr) {
            lv_obj_set_style_text_color(widget.state, UiTheme::muted(), 0);
        }
        if (widget.meter != nullptr) {
            lv_obj_set_style_bg_color(widget.meter,
                UiTheme::muted(), LV_PART_INDICATOR);
        }
        return;
    }
    const lv_color_t color = attention >= 2
        ? UiTheme::danger() : attention == 1
            ? UiTheme::warning() : UiTheme::text();
    if (widget.value != nullptr) {
        lv_obj_set_style_text_color(widget.value, color, 0);
    }
    if (widget.state != nullptr) {
        lv_obj_set_style_text_color(widget.state,
            attention == 0 ? UiTheme::muted() : color, 0);
    }
    if (widget.meter != nullptr) {
        lv_obj_set_style_bg_color(widget.meter,
            attention == 0 ? UiTheme::accent() : color,
            LV_PART_INDICATOR);
    }
}

bool adoptClassicWidget(
    RuntimeWidget &widget,
    const DashboardClassicWidgetObjects &objects,
    uint8_t index
) {
    widget.panel = objects.panel;
    widget.title = objects.title;
    widget.value = objects.value;
    widget.unit = objects.unit;
    widget.state = objects.state;
    widget.image = objects.image;
    if (widget.panel == nullptr) return false;
    lv_obj_add_flag(widget.panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(widget.panel, handleWidgetEvent,
        LV_EVENT_PRESSED, (void *)(intptr_t)index);
    lv_obj_add_event_cb(widget.panel, handleWidgetEvent,
        LV_EVENT_CLICKED, (void *)(intptr_t)index);
    lv_obj_add_event_cb(widget.panel, handleWidgetEvent,
        LV_EVENT_PRESSING, (void *)(intptr_t)index);
    lv_obj_add_event_cb(widget.panel, handleWidgetEvent,
        LV_EVENT_RELEASED, (void *)(intptr_t)index);
    lv_obj_add_event_cb(widget.panel, handleWidgetEvent,
        LV_EVENT_PRESS_LOST, (void *)(intptr_t)index);
    stylePanel(widget, false);
    return true;
}

bool buildCommon(RuntimeWidget &widget, lv_obj_t *parent, uint8_t index) {
    if (widget.configuration == nullptr || parent == nullptr) return false;
    const DashboardWidget &configuration = *widget.configuration;
    DashboardClassicWidgetObjects objects;
    if (!DashboardClassicWidget_buildData(parent,
            gridX(configuration.x), gridY(configuration.y),
            gridX(configuration.width), gridY(configuration.height),
            defaultTitle(configuration), objects)) return false;
    if (!adoptClassicWidget(widget, objects, index)) return false;
    const bool titleVisible =
        (configuration.flags & DASHBOARD_WIDGET_FLAG_HIDE_TITLE) == 0;
    const bool unitVisible =
        (configuration.flags & DASHBOARD_WIDGET_FLAG_SHOW_UNIT) != 0;
    UiTheme::setVisible(widget.title, titleVisible);
    UiTheme::setVisible(widget.unit, unitVisible);
    UiTheme::setVisible(widget.state,
        DashboardWidget_presentation(configuration) !=
            DASHBOARD_WIDGET_PRESENTATION_SMALL);
    if (unitVisible) {
        lv_obj_set_width(widget.state,
            gridX(configuration.width) - 60);
        lv_obj_set_width(widget.unit, 42);
        lv_obj_set_x(widget.unit, gridX(configuration.width) - 50);
    }
    if ((configuration.flags & DASHBOARD_WIDGET_FLAG_LARGE_VALUE) != 0) {
        lv_obj_set_style_text_font(widget.value, UiTheme::heroFont(), 0);
    }
    return true;
}

bool buildValue(RuntimeWidget &widget, lv_obj_t *parent, uint8_t index) {
    return buildCommon(widget, parent, index);
}

bool buildMeter(RuntimeWidget &widget, lv_obj_t *parent, uint8_t index) {
    if (!buildCommon(widget, parent, index)) return false;
    widget.meter = lv_bar_create(widget.panel);
    if (widget.meter == nullptr) return false;
    lv_obj_set_size(widget.meter,
        gridX(widget.configuration->width) - 12, 4);
    lv_obj_align(widget.meter, LV_ALIGN_BOTTOM_MID, 0, -2);
    lv_bar_set_range(widget.meter, 0, 100);
    lv_bar_set_value(widget.meter, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(widget.meter, UiTheme::track(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(widget.meter, UiTheme::accent(),
        LV_PART_INDICATOR);
    const DashboardDataSourceDefinition *definition =
        DashboardDataSource_definition(widget.configuration->source);
    if (definition != nullptr && definition->minimum < 0 &&
        definition->maximum > 0) {
        widget.neutralMarker = lv_obj_create(widget.panel);
        lv_obj_remove_style_all(widget.neutralMarker);
        const int meterWidth =
            gridX(widget.configuration->width) - 12;
        const int markerX = 6 + (int)(
            ((int64_t)-definition->minimum * meterWidth) /
            ((int64_t)definition->maximum - definition->minimum)
        );
        lv_obj_set_pos(widget.neutralMarker, markerX,
            gridY(widget.configuration->height) - 9);
        lv_obj_set_size(widget.neutralMarker, 1, 8);
        lv_obj_set_style_bg_color(widget.neutralMarker, UiTheme::muted(), 0);
        lv_obj_set_style_bg_opa(widget.neutralMarker, LV_OPA_COVER, 0);
    }
    const bool showState = DashboardWidget_presentation(
        *widget.configuration) != DASHBOARD_WIDGET_PRESENTATION_SMALL;
    UiTheme::setVisible(widget.state, showState);
    if (showState) {
        lv_obj_align(widget.state, LV_ALIGN_BOTTOM_LEFT, 6, -9);
        lv_obj_align(widget.unit, LV_ALIGN_BOTTOM_RIGHT, -6, -9);
    }
    return true;
}

bool buildModel(RuntimeWidget &widget, lv_obj_t *parent, uint8_t index) {
    if (widget.configuration == nullptr) return false;
    const DashboardWidget &configuration = *widget.configuration;
    DashboardClassicWidgetObjects objects;
    if (!DashboardClassicWidget_buildModel(parent,
            gridX(configuration.x), gridY(configuration.y),
            gridX(configuration.width), gridY(configuration.height),
            objects)) return false;
    widget.auxBars[0] = objects.button;
    widget.auxLabels[0] = objects.labels[0];
    return adoptClassicWidget(widget, objects, index);
}

bool buildClock(RuntimeWidget &widget, lv_obj_t *parent, uint8_t index) {
    return buildCommon(widget, parent, index);
}

bool buildTimer(RuntimeWidget &widget, lv_obj_t *parent, uint8_t index) {
    if (!buildCommon(widget, parent, index)) return false;
    UiTheme::setVisible(widget.unit, false);
    lv_obj_set_style_text_font(widget.title, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(widget.title, UiTheme::text(), 0);
    lv_obj_set_pos(widget.title, 8, 4);
    lv_obj_set_width(widget.title,
        gridX(widget.configuration->width) - 16);
    lv_obj_set_style_text_font(widget.value, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_align(widget.value, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_pos(widget.value, 8, 19);
    lv_obj_set_width(widget.value,
        gridX(widget.configuration->width) - 16);
    lv_obj_set_style_text_font(widget.state, &lv_font_montserrat_10, 0);
    lv_obj_set_pos(widget.state, 8, 39);
    lv_obj_set_width(widget.state,
        gridX(widget.configuration->width) - 16);
    UiTheme::setVisible(widget.state, true);
    return true;
}

bool buildBatterySummary(
    RuntimeWidget &widget,
    lv_obj_t *parent,
    uint8_t index
) {
    if (widget.configuration == nullptr) return false;
    const DashboardWidget &configuration = *widget.configuration;
    DashboardClassicWidgetObjects objects;
    if (!DashboardClassicWidget_buildBattery(parent,
            gridX(configuration.x), gridY(configuration.y),
            gridX(configuration.width), gridY(configuration.height),
            objects)) return false;
    for (uint8_t i = 0; i < 3; i++) widget.auxLabels[i] = objects.labels[i];
    for (uint8_t i = 0; i < 2; i++) widget.auxBars[i] = objects.bars[i];
    return adoptClassicWidget(widget, objects, index);
}

bool buildSignalSummary(
    RuntimeWidget &widget,
    lv_obj_t *parent,
    uint8_t index
) {
    if (widget.configuration == nullptr) return false;
    const DashboardWidget &configuration = *widget.configuration;
    DashboardClassicWidgetObjects objects;
    if (!DashboardClassicWidget_buildSignal(parent,
            gridX(configuration.x), gridY(configuration.y),
            gridX(configuration.width), gridY(configuration.height),
            objects)) return false;
    widget.auxLabels[0] = objects.labels[0];
    for (uint8_t i = 0; i < 5; i++) widget.auxBars[i] = objects.bars[i];
    return adoptClassicWidget(widget, objects, index);
}

bool buildRfSummary(
    RuntimeWidget &widget,
    lv_obj_t *parent,
    uint8_t index
) {
    if (widget.configuration == nullptr) return false;
    const DashboardWidget &configuration = *widget.configuration;
    DashboardClassicWidgetObjects objects;
    if (!DashboardClassicWidget_buildRf(parent,
            gridX(configuration.x), gridY(configuration.y),
            gridX(configuration.width), gridY(configuration.height),
            objects)) return false;
    for (uint8_t i = 0; i < 4; i++) widget.auxLabels[i] = objects.labels[i];
    widget.auxBars[0] = objects.button;
    return adoptClassicWidget(widget, objects, index);
}

bool buildShortcut(RuntimeWidget &widget, lv_obj_t *parent, uint8_t index) {
    if (!buildCommon(widget, parent, index)) return false;
    UiTheme::setVisible(widget.unit, false);
    UiTheme::setVisible(widget.state, false);
    return true;
}

bool buildChannelMonitor(
    RuntimeWidget &widget,
    lv_obj_t *parent,
    uint8_t index
) {
    if (widget.configuration == nullptr) return false;
    const DashboardWidget &configuration = *widget.configuration;
    const uint8_t channelCount =
        DashboardWidget_channelCount(configuration);
    DashboardClassicWidgetObjects objects;
    if (!DashboardClassicWidget_buildChannels(parent,
            gridX(configuration.x), gridY(configuration.y),
            gridX(configuration.width), gridY(configuration.height),
            channelCount, objects)) return false;
    for (uint8_t channel = 0; channel < channelCount; channel++) {
        widget.channelValues[channel] = INT16_MIN;
        widget.channelBars[channel] = objects.bars[channel];
    }
    return adoptClassicWidget(widget, objects, index);
}

uint32_t refreshInterval(const RuntimeWidget &widget) {
    if (widget.configuration == nullptr) return 1000;
    const DashboardDataSourceDefinition *definition =
        DashboardDataSource_definition(widget.configuration->source);
    if (definition != nullptr &&
        widget.configuration->source != DASHBOARD_SOURCE_NONE) {
        return definition->refreshIntervalMs;
    }
    return widget.configuration->type == DASHBOARD_WIDGET_CLOCK ? 1000 : 250;
}

bool refreshDue(RuntimeWidget &widget, uint32_t nowMs) {
    if (!widget.snapshotReady) return true;
    return (int32_t)(nowMs - widget.nextRefreshAtMs) >= 0;
}

void completeRefresh(RuntimeWidget &widget, uint32_t nowMs) {
    widget.snapshotReady = true;
    widget.nextRefreshAtMs = nowMs + refreshInterval(widget);
}

void updateData(
    RuntimeWidget &widget,
    const DashboardWidgetRuntimeSnapshot &snapshot
) {
    if (widget.configuration == nullptr) return;
    const uint32_t nowMs = snapshot.data != nullptr
        ? snapshot.data->nowMs : 0;
    if (!refreshDue(widget, nowMs)) return;

    DashboardDataSample sample;
    if (snapshot.data == nullptr || !DashboardDataSource_collect(
            *snapshot.data,
            widget.configuration->source,
            widget.configuration->option,
            sample)) {
        sample = DashboardDataSample();
        sample.availability = DASHBOARD_DATA_UNSUPPORTED;
        snprintf(sample.stateText, sizeof(sample.stateText), "UNAVAILABLE");
    }
    setLabelIfChanged(widget.value, widget.valueText,
        sizeof(widget.valueText), sample.valueText);
    setLabelIfChanged(widget.unit, widget.unitText,
        sizeof(widget.unitText), sample.unit);
    setLabelIfChanged(widget.state, widget.stateText,
        sizeof(widget.stateText), sample.stateText);
    if (widget.availability != sample.availability) {
        widget.availability = sample.availability;
        styleAvailability(widget, sample.availability);
    }
    const uint8_t attention = sampleAttention(widget, sample);
    if (widget.attention != attention) {
        widget.attention = attention;
        styleAttention(widget, attention);
    }
    if (widget.meter != nullptr && sample.numeric &&
        widget.numericValue != sample.value) {
        widget.numericValue = sample.value;
        const DashboardDataSourceDefinition *definition =
            DashboardDataSource_definition(widget.configuration->source);
        int32_t percent = 0;
        if (definition != nullptr &&
            definition->maximum > definition->minimum) {
            percent = (int32_t)(
                ((int64_t)sample.value - definition->minimum) * 100 /
                ((int64_t)definition->maximum - definition->minimum)
            );
        }
        if (percent < 0) percent = 0;
        if (percent > 100) percent = 100;
        lv_bar_set_value(widget.meter, percent, LV_ANIM_OFF);
    }
    completeRefresh(widget, nowMs);
}

void updateModel(
    RuntimeWidget &widget,
    const DashboardWidgetRuntimeSnapshot &snapshot
) {
    const uint32_t nowMs = snapshot.data != nullptr
        ? snapshot.data->nowMs : 0;
    if (!refreshDue(widget, nowMs)) return;
    const char *modelName =
        snapshot.modelName != nullptr && snapshot.modelName[0] != '\0'
            ? snapshot.modelName : "UNNAMED";
    if (widget.configuration != nullptr &&
        DashboardWidget_presentation(*widget.configuration) ==
            DASHBOARD_WIDGET_PRESENTATION_LARGE) {
        char value[20];
        snprintf(value, sizeof(value), "%02u: %.14s",
            snapshot.modelIndex, modelName);
        setLabelIfChanged(widget.title, widget.auxText[5],
            sizeof(widget.auxText[5]), "MODEL");
        setLabelIfChanged(widget.value, widget.valueText,
            sizeof(widget.valueText), value);
    } else {
        setLabelIfChanged(widget.value, widget.valueText,
            sizeof(widget.valueText), modelName);
    }
    setLabelIfChanged(widget.state, widget.stateText,
        sizeof(widget.stateText),
        snapshot.modelDescription != nullptr ? snapshot.modelDescription : "");
    if (widget.image != nullptr && widget.imageSource != snapshot.modelImage) {
        widget.imageSource = snapshot.modelImage;
        if (widget.imageSource != nullptr) {
            lv_image_set_src(widget.image, widget.imageSource);
            if (widget.configuration != nullptr &&
                DashboardWidget_presentation(*widget.configuration) ==
                    DASHBOARD_WIDGET_PRESENTATION_LARGE) {
                lv_image_set_inner_align(
                    widget.image, LV_IMAGE_ALIGN_CONTAIN);
            } else {
                lv_obj_align(widget.image, LV_ALIGN_CENTER, 0, -26);
            }
            UiTheme::setVisible(widget.image, true);
        } else {
            UiTheme::setVisible(widget.image, false);
        }
    }
    if (widget.availability != DASHBOARD_DATA_AVAILABLE) {
        widget.availability = DASHBOARD_DATA_AVAILABLE;
        styleAvailability(widget, DASHBOARD_DATA_AVAILABLE);
    }
    completeRefresh(widget, nowMs);
}

void updateClock(
    RuntimeWidget &widget,
    const DashboardWidgetRuntimeSnapshot &snapshot
) {
    const uint32_t nowMs = snapshot.data != nullptr
        ? snapshot.data->nowMs : 0;
    if (!refreshDue(widget, nowMs)) return;
    setLabelIfChanged(widget.value, widget.valueText,
        sizeof(widget.valueText),
        snapshot.timeText != nullptr ? snapshot.timeText : "--:--");
    setLabelIfChanged(widget.state, widget.stateText,
        sizeof(widget.stateText),
        snapshot.dateText != nullptr ? snapshot.dateText : "NO DATE");
    if (widget.availability != DASHBOARD_DATA_AVAILABLE) {
        widget.availability = DASHBOARD_DATA_AVAILABLE;
        styleAvailability(widget, DASHBOARD_DATA_AVAILABLE);
    }
    completeRefresh(widget, nowMs);
}

void updateShortcut(
    RuntimeWidget &widget,
    const DashboardWidgetRuntimeSnapshot &snapshot
) {
    const uint32_t nowMs = snapshot.data != nullptr
        ? snapshot.data->nowMs : 0;
    if (!refreshDue(widget, nowMs)) return;
    setLabelIfChanged(widget.value, widget.valueText,
        sizeof(widget.valueText), actionLabel(widget.configuration->action));
    if (widget.availability != DASHBOARD_DATA_AVAILABLE) {
        widget.availability = DASHBOARD_DATA_AVAILABLE;
        styleAvailability(widget, DASHBOARD_DATA_AVAILABLE);
    }
    completeRefresh(widget, nowMs);
}

void valueWithUnit(
    const DashboardDataSample &sample,
    char *text,
    size_t size
) {
    if (sample.availability == DASHBOARD_DATA_AVAILABLE) {
        const size_t unitLength = strnlen(sample.unit, sizeof(sample.unit));
        const int valueLimit = size > unitLength + 1
            ? (int)(size - unitLength - 1) : 0;
        snprintf(text, size, "%.*s%s", valueLimit,
            sample.valueText, sample.unit);
    } else {
        snprintf(text, size, "--.-%s", sample.unit);
    }
}

void updateBatterySummary(
    RuntimeWidget &widget,
    const DashboardWidgetRuntimeSnapshot &snapshot
) {
    const uint32_t nowMs = snapshot.data != nullptr
        ? snapshot.data->nowMs : 0;
    if (!refreshDue(widget, nowMs)) return;
    DashboardDataSample tx;
    DashboardDataSample rx;
    if (snapshot.data != nullptr) {
        DashboardDataSource_collect(*snapshot.data,
            DASHBOARD_SOURCE_TX_BATTERY, 0, tx);
        DashboardDataSource_collect(*snapshot.data,
            DASHBOARD_SOURCE_RX_BATTERY, 0, rx);
    }
    char text[20];
    valueWithUnit(tx, text, sizeof(text));
    setLabelIfChanged(widget.value, widget.valueText,
        sizeof(widget.valueText), text);
    valueWithUnit(rx, text, sizeof(text));
    setLabelIfChanged(widget.auxLabels[2], widget.auxText[2],
        sizeof(widget.auxText[2]), text);
    const uint8_t percentages[2] = {
        percentFromState(tx.stateText), percentFromState(rx.stateText)
    };
    for (uint8_t index = 0; index < 2; index++) {
        if (widget.auxBars[index] == nullptr ||
            widget.auxValues[index] == percentages[index]) continue;
        widget.auxValues[index] = percentages[index];
        lv_bar_set_value(widget.auxBars[index], percentages[index],
            LV_ANIM_OFF);
    }
    const DashboardDataAvailability availability =
        tx.availability == DASHBOARD_DATA_AVAILABLE ||
        rx.availability == DASHBOARD_DATA_AVAILABLE
            ? DASHBOARD_DATA_AVAILABLE : DASHBOARD_DATA_NO_DATA;
    if (widget.availability != availability) {
        widget.availability = availability;
        lv_obj_set_style_text_color(widget.value,
            tx.availability == DASHBOARD_DATA_AVAILABLE
                ? UiTheme::text() : UiTheme::muted(), 0);
        lv_obj_set_style_text_color(widget.auxLabels[2],
            rx.availability == DASHBOARD_DATA_AVAILABLE
                ? UiTheme::text() : UiTheme::muted(), 0);
    }
    completeRefresh(widget, nowMs);
}

void updateSignalSummary(
    RuntimeWidget &widget,
    const DashboardWidgetRuntimeSnapshot &snapshot
) {
    const uint32_t nowMs = snapshot.data != nullptr
        ? snapshot.data->nowMs : 0;
    if (!refreshDue(widget, nowMs)) return;
    DashboardDataSample rssi;
    DashboardDataSample lq;
    if (snapshot.data != nullptr) {
        DashboardDataSource_collect(*snapshot.data,
            DASHBOARD_SOURCE_RSSI, 0, rssi);
        DashboardDataSource_collect(*snapshot.data,
            DASHBOARD_SOURCE_LINK_QUALITY, 0, lq);
    }
    char text[20];
    snprintf(text, sizeof(text), "RSSI %.14s",
        rssi.availability == DASHBOARD_DATA_AVAILABLE
            ? rssi.valueText : "--");
    setLabelIfChanged(widget.value, widget.valueText,
        sizeof(widget.valueText), text);
    snprintf(text, sizeof(text), "LQ %.15s%%",
        lq.availability == DASHBOARD_DATA_AVAILABLE
            ? lq.valueText : "--");
    setLabelIfChanged(widget.auxLabels[0], widget.auxText[0],
        sizeof(widget.auxText[0]), text);
    const int quality = lq.availability == DASHBOARD_DATA_AVAILABLE
        ? lq.value : 0;
    for (uint8_t index = 0; index < 5; index++) {
        const bool active = quality >= (index + 1) * 20;
        const int16_t next = active ? 1 : 0;
        if (widget.auxValues[index] == next) continue;
        widget.auxValues[index] = next;
        if (widget.auxBars[index] != nullptr) {
            lv_obj_set_style_bg_color(widget.auxBars[index],
                active ? UiTheme::success() : UiTheme::track(), 0);
        }
    }
    widget.availability = lq.availability;
    completeRefresh(widget, nowMs);
}

void updateRfSummary(
    RuntimeWidget &widget,
    const DashboardWidgetRuntimeSnapshot &snapshot
) {
    const uint32_t nowMs = snapshot.data != nullptr
        ? snapshot.data->nowMs : 0;
    if (!refreshDue(widget, nowMs)) return;
    DashboardDataSample packet;
    DashboardDataSample power;
    if (snapshot.data != nullptr) {
        DashboardDataSource_collect(*snapshot.data,
            DASHBOARD_SOURCE_PACKET_RATE, 0, packet);
        DashboardDataSource_collect(*snapshot.data,
            DASHBOARD_SOURCE_RF_POWER, 0, power);
    }
    setLabelIfChanged(widget.value, widget.valueText,
        sizeof(widget.valueText),
        packet.availability == DASHBOARD_DATA_AVAILABLE
            ? packet.valueText : "--");
    char text[20];
    snprintf(text, sizeof(text), "%.11s%.7s",
        power.availability == DASHBOARD_DATA_AVAILABLE
            ? power.valueText : "--",
        power.unit[0] != '\0' ? power.unit : "mW");
    setLabelIfChanged(widget.auxLabels[2], widget.auxText[2],
        sizeof(widget.auxText[2]), text);
    widget.availability = packet.availability == DASHBOARD_DATA_AVAILABLE ||
        power.availability == DASHBOARD_DATA_AVAILABLE
            ? DASHBOARD_DATA_AVAILABLE : DASHBOARD_DATA_NO_DATA;
    completeRefresh(widget, nowMs);
}

void updateChannelMonitor(
    RuntimeWidget &widget,
    const DashboardWidgetRuntimeSnapshot &snapshot
) {
    const uint32_t nowMs = snapshot.data != nullptr
        ? snapshot.data->nowMs : 0;
    if (!refreshDue(widget, nowMs)) return;
    bool found = false;
    const uint8_t firstChannel = 0;
    const uint8_t channelCount = widget.configuration != nullptr
        ? DashboardWidget_channelCount(*widget.configuration) : 12;
    for (uint8_t index = 0; index < channelCount; index++) {
        const DashboardDataReading *reading = snapshot.data != nullptr
            ? &snapshot.data->outputChannels[firstChannel + index] : nullptr;
        const bool configured = reading != nullptr && reading->configured;
        const bool valid = configured && reading->valid;
        const int16_t value = valid
            ? (int16_t)(reading->value < -100 ? -100 :
                reading->value > 100 ? 100 : reading->value)
            : configured ? 0 : -100;
        found = found || valid;
        if (widget.channelConfigured[index] != configured) {
            widget.channelConfigured[index] = configured;
            if (widget.channelBars[index] != nullptr) {
                lv_obj_set_style_bg_color(widget.channelBars[index],
                    configured ? UiTheme::accent() : UiTheme::muted(),
                    LV_PART_INDICATOR);
            }
        }
        if (widget.channelValues[index] != value &&
            widget.channelBars[index] != nullptr) {
            widget.channelValues[index] = value;
            lv_bar_set_value(widget.channelBars[index], (value + 100) * 10,
                LV_ANIM_OFF);
        }
    }
    const DashboardDataAvailability next = found
        ? DASHBOARD_DATA_AVAILABLE : DASHBOARD_DATA_NOT_CONFIGURED;
    if (widget.availability != next) {
        widget.availability = next;
        styleAvailability(widget, next);
    }
    completeRefresh(widget, nowMs);
}

void cleanupCommon(RuntimeWidget &widget) {
    widget = RuntimeWidget();
}

int configuredAction(const RuntimeWidget &widget) {
    if (widget.configuration == nullptr) return -1;
    return DashboardWidget_actionId(widget.configuration->action);
}

const RuntimeHandler HANDLERS[] = {
    {nullptr, nullptr, nullptr, cleanupCommon},
    {buildModel, updateModel, configuredAction, cleanupCommon},
    {buildClock, updateClock, configuredAction, cleanupCommon},
    {buildValue, updateData, configuredAction, cleanupCommon},
    {buildMeter, updateData, configuredAction, cleanupCommon},
    {buildTimer, updateData, configuredAction, cleanupCommon},
    {buildValue, updateData, configuredAction, cleanupCommon},
    {buildValue, updateData, configuredAction, cleanupCommon},
    {buildValue, updateData, configuredAction, cleanupCommon},
    {buildChannelMonitor, updateChannelMonitor, configuredAction,
        cleanupCommon},
    {buildShortcut, updateShortcut, configuredAction, cleanupCommon},
    {nullptr, nullptr, nullptr, cleanupCommon},
    {buildBatterySummary, updateBatterySummary, configuredAction,
        cleanupCommon},
    {buildSignalSummary, updateSignalSummary, configuredAction,
        cleanupCommon},
    {buildRfSummary, updateRfSummary, configuredAction, cleanupCommon}
};

static_assert(
    sizeof(HANDLERS) / sizeof(HANDLERS[0]) == DASHBOARD_WIDGET_COUNT,
    "Every dashboard widget type needs runtime behavior"
);

void cleanupPage() {
    for (uint8_t index = 0; index < runtimeWidgetCount; index++) {
        const DashboardWidget *configuration =
            runtimeWidgets[index].configuration;
        const RuntimeHandler *handler = configuration != nullptr &&
                configuration->type < DASHBOARD_WIDGET_COUNT
            ? &HANDLERS[configuration->type]
            : nullptr;
        if (handler != nullptr && handler->cleanup != nullptr) {
            handler->cleanup(runtimeWidgets[index]);
        }
    }
    runtimeWidgetCount = 0;
    focusedWidget = -1;
    if (pageHost != nullptr) {
        lv_obj_delete(pageHost);
        pageHost = nullptr;
    }
}

void updatePageIndicator() {
    if (root == nullptr) return;
    if (!layoutReady || activeLayout.pageCount <= 1) {
        if (pageIndicator != nullptr) {
            lv_obj_delete(pageIndicator);
            pageIndicator = nullptr;
        }
        return;
    }
    if (pageIndicator == nullptr) {
        pageIndicator = lv_label_create(root);
        lv_obj_set_style_text_font(pageIndicator, UiTheme::bodyFont(), 0);
        lv_obj_set_style_text_color(pageIndicator, UiTheme::muted(), 0);
        lv_obj_set_style_bg_color(pageIndicator, UiTheme::surface(), 0);
        lv_obj_set_style_bg_opa(pageIndicator, LV_OPA_70, 0);
        lv_obj_set_style_pad_hor(pageIndicator, 5, 0);
        lv_obj_set_style_pad_ver(pageIndicator, 1, 0);
        lv_obj_set_style_radius(pageIndicator, 5, 0);
    }
    char text[12];
    snprintf(text, sizeof(text), "%u / %u",
        activePage + 1U, activeLayout.pageCount);
    lv_label_set_text(pageIndicator, text);
    lv_obj_align(pageIndicator, LV_ALIGN_BOTTOM_MID, 0, -1);
    lv_obj_move_foreground(pageIndicator);
}

void setFocus(int8_t index) {
    if (index < -1 || index >= (int8_t)runtimeWidgetCount ||
        index == focusedWidget) return;
    const int8_t previous = focusedWidget;
    focusedWidget = index;
    if (previous >= 0) stylePanel(runtimeWidgets[previous], false);
    if (focusedWidget >= 0) stylePanel(runtimeWidgets[focusedWidget], true);
}

int8_t runtimeIndexForPageIndex(int8_t pageIndex) {
    if (pageIndex < 0) return -1;
    for (uint8_t index = 0; index < runtimeWidgetCount; index++) {
        if (runtimeWidgets[index].pageIndex == (uint8_t)pageIndex) {
            return (int8_t)index;
        }
    }
    return -1;
}

bool buildPage() {
    cleanupPage();
    if (root == nullptr || !layoutReady ||
        activePage >= activeLayout.pageCount) return false;

    pageHost = lv_obj_create(root);
    if (pageHost == nullptr) return false;
    lv_obj_remove_style_all(pageHost);
    lv_obj_set_pos(pageHost, 0, 0);
    lv_obj_set_size(pageHost, DisplayConfig_width(), dashboardHeight());
    lv_obj_clear_flag(pageHost, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(pageHost, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(pageHost, handlePageGesture, LV_EVENT_GESTURE, nullptr);

    const DashboardPage &storedPage = activeLayout.pages[activePage];
    preparePresentationPage(storedPage);
    const DashboardPage &page = presentationPage;
    for (uint8_t index = 0; index < page.widgetCount; index++) {
        const DashboardWidget &configuration = page.widgets[index];
        if (configuration.type == DASHBOARD_WIDGET_NONE ||
            configuration.type >= DASHBOARD_WIDGET_COUNT) continue;
        RuntimeWidget &runtime = runtimeWidgets[runtimeWidgetCount];
        runtime = RuntimeWidget();
        runtime.configuration = &configuration;
        runtime.pageIndex = index;
        const RuntimeHandler &handler = HANDLERS[configuration.type];
        if (handler.build == nullptr ||
            !handler.build(runtime, pageHost, runtimeWidgetCount)) {
            if (runtime.panel != nullptr) lv_obj_delete(runtime.panel);
            runtime = RuntimeWidget();
            cleanupPage();
            return false;
        }
        runtimeWidgetCount++;
    }
    const bool editing = selectCallback != nullptr || moveCallback != nullptr;
    setFocus(editing
        ? runtimeIndexForPageIndex(DashboardWidget_firstFocusIndex(page))
        : -1);
    updatePageIndicator();
    return runtimeWidgetCount > 0;
}

bool activateWidget(uint8_t index) {
    if (index >= runtimeWidgetCount ||
        runtimeWidgets[index].configuration == nullptr) return false;
    const RuntimeWidget &widget = runtimeWidgets[index];
    if (selectCallback != nullptr) {
        selectCallback(widget.pageIndex);
        return true;
    }
    const RuntimeHandler &handler = HANDLERS[widget.configuration->type];
    const int actionId = handler.action != nullptr
        ? handler.action(widget) : -1;
    if (widget.configuration->action == DASHBOARD_ACTION_NONE) return false;
    if (actionId < 0 || activateCallback == nullptr) {
        if (noticeCallback != nullptr) {
            noticeCallback("DASHBOARD", "ACTION UNAVAILABLE");
        }
        return false;
    }
    activateCallback(actionId);
    return true;
}

void schedulePage(uint8_t page) {
    if (!layoutReady || page >= activeLayout.pageCount) return;
    pendingPage = page;
    if (pageChangeScheduled) return;
    pageChangeScheduled =
        lv_async_call(applyPendingPage, nullptr) == LV_RESULT_OK;
}

void applyPendingPage(void *) {
    pageChangeScheduled = false;
    if (pendingPage == NO_PENDING_PAGE) return;
    const uint8_t next = pendingPage;
    pendingPage = NO_PENDING_PAGE;
    DashboardWidgetRuntime_setPage(next);
}

void handlePageGesture(lv_event_t *event) {
    lv_indev_t *input = lv_event_get_indev(event);
    if (input == nullptr || !layoutReady || activeLayout.pageCount <= 1) return;
    const lv_dir_t direction = lv_indev_get_gesture_dir(input);
    if (direction == LV_DIR_LEFT) {
        schedulePage((activePage + 1U) % activeLayout.pageCount);
    } else if (direction == LV_DIR_RIGHT) {
        schedulePage((activePage + activeLayout.pageCount - 1U) %
            activeLayout.pageCount);
    } else {
        return;
    }
    lv_indev_wait_release(input);
    lv_event_stop_processing(event);
}

void handleWidgetEvent(lv_event_t *event) {
    const uint8_t index = (uint8_t)(intptr_t)lv_event_get_user_data(event);
    if (index >= runtimeWidgetCount) return;
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        setFocus((int8_t)index);
        if (moveCallback != nullptr && runtimeWidgets[index].panel != nullptr) {
            lv_obj_move_foreground(runtimeWidgets[index].panel);
            lv_indev_t *input = lv_event_get_indev(event);
            if (input != nullptr) {
                lv_indev_get_point(input, &dragStartPoint);
                dragActive = true;
                dragWidget = index;
                dragStartX = lv_obj_get_x(runtimeWidgets[index].panel);
                dragStartY = lv_obj_get_y(runtimeWidgets[index].panel);
            }
        }
    } else if (code == LV_EVENT_PRESSING && dragActive &&
        dragWidget == index && moveCallback != nullptr) {
        lv_indev_t *input = lv_event_get_indev(event);
        RuntimeWidget &widget = runtimeWidgets[index];
        if (input == nullptr || widget.panel == nullptr ||
            widget.configuration == nullptr) return;
        lv_obj_move_foreground(widget.panel);
        lv_point_t point;
        lv_indev_get_point(input, &point);
        int x = dragStartX + point.x - dragStartPoint.x;
        int y = dragStartY + point.y - dragStartPoint.y;
        const int maximumX = gridX(
            presentationColumns() - widget.configuration->width);
        const int maximumY = gridY(
            presentationRows() - widget.configuration->height);
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        if (x > maximumX) x = maximumX;
        if (y > maximumY) y = maximumY;
        lv_obj_set_pos(widget.panel, x, y);
    } else if (code == LV_EVENT_RELEASED && dragActive &&
        dragWidget == index) {
        dragActive = false;
        RuntimeWidget &widget = runtimeWidgets[index];
        if (moveCallback != nullptr && widget.panel != nullptr) {
            pendingMoveWidget = widget.pageIndex;
            if (DisplayConfig_isPortrait() &&
                activePage < activeLayout.pageCount) {
                const int movedX = lv_obj_get_x(widget.panel) - dragStartX;
                const int movedY = lv_obj_get_y(widget.panel) - dragStartY;
                const int centerX = lv_obj_get_x(widget.panel) +
                    lv_obj_get_width(widget.panel) / 2;
                const int centerY = lv_obj_get_y(widget.panel) +
                    lv_obj_get_height(widget.panel) / 2;
                int nearest = -1;
                int nearestDistance = INT_MAX;
                for (uint8_t candidate = 0;
                     candidate < runtimeWidgetCount; candidate++) {
                    if (candidate == index ||
                        runtimeWidgets[candidate].panel == nullptr) continue;
                    lv_obj_t *panel = runtimeWidgets[candidate].panel;
                    const int dx = centerX -
                        (lv_obj_get_x(panel) + lv_obj_get_width(panel) / 2);
                    const int dy = centerY -
                        (lv_obj_get_y(panel) + lv_obj_get_height(panel) / 2);
                    const int distance = dx * dx + dy * dy;
                    if (distance < nearestDistance) {
                        nearestDistance = distance;
                        nearest = candidate;
                    }
                }
                const DashboardPage &stored = activeLayout.pages[activePage];
                const bool movedEnough = movedX * movedX + movedY * movedY > 16;
                const uint8_t targetPageIndex = movedEnough && nearest >= 0
                    ? runtimeWidgets[nearest].pageIndex : widget.pageIndex;
                if (targetPageIndex < stored.widgetCount) {
                    pendingMoveX = stored.widgets[targetPageIndex].x;
                    pendingMoveY = stored.widgets[targetPageIndex].y;
                } else {
                    pendingMoveX = stored.widgets[widget.pageIndex].x;
                    pendingMoveY = stored.widgets[widget.pageIndex].y;
                }
            } else {
                pendingMoveX = pixelToGridX(lv_obj_get_x(widget.panel));
                pendingMoveY = pixelToGridY(lv_obj_get_y(widget.panel));
            }
            if (!moveScheduled) {
                moveScheduled =
                    lv_async_call(applyPendingMove, nullptr) == LV_RESULT_OK;
            }
        }
    } else if (code == LV_EVENT_PRESS_LOST && dragActive &&
        dragWidget == index) {
        dragActive = false;
        if (runtimeWidgets[index].panel != nullptr) {
            lv_obj_set_pos(
                runtimeWidgets[index].panel, dragStartX, dragStartY);
        }
    } else if (code == LV_EVENT_CLICKED) {
        activateWidget(index);
    }
}

void applyPendingMove(void *) {
    moveScheduled = false;
    if (moveCallback != nullptr) {
        moveCallback(
            pendingMoveWidget,
            pendingMoveX,
            pendingMoveY,
            true
        );
    }
}

void createRoot() {
    if (root != nullptr || owner == nullptr) return;
    root = lv_obj_create(owner);
    lv_obj_remove_style_all(root);
    lv_obj_set_pos(root, 0, UI_HEADER_HEIGHT + 2);
    lv_obj_set_size(root, DisplayConfig_width(), dashboardHeight());
    lv_obj_set_style_bg_color(root, UiTheme::background(), 0);
    lv_obj_set_style_bg_grad_color(root, UiTheme::backgroundBottom(), 0);
    lv_obj_set_style_bg_grad_dir(root, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);
}

}  // namespace

void DashboardWidgetRuntime_begin(
    lv_obj_t *parent,
    DashboardWidgetRuntime_ActivateFn activate,
    DashboardWidgetRuntime_NoticeFn notice
) {
    if (owner != parent && root != nullptr) DashboardWidgetRuntime_destroy();
    owner = parent;
    activateCallback = activate;
    noticeCallback = notice;
}

void DashboardWidgetRuntime_setSelectionCallback(
    DashboardWidgetRuntime_SelectFn callback
) {
    selectCallback = callback;
}

void DashboardWidgetRuntime_setMoveCallback(
    DashboardWidgetRuntime_MoveFn callback
) {
    moveCallback = callback;
    if (callback == nullptr) dragActive = false;
}

DashboardLayoutValidationResult DashboardWidgetRuntime_setLayout(
    const DashboardLayoutSchema1 &layout
) {
    DashboardLayoutSchema1 candidate = layout;
    const DashboardLayoutValidationResult result =
        DashboardLayout_loadOrDefault(candidate);
    activeLayout = candidate;
    layoutReady = true;
    activePage = activeLayout.defaultPage < activeLayout.pageCount
        ? activeLayout.defaultPage : 0;
    pendingPage = NO_PENDING_PAGE;
    if (root != nullptr) {
        const bool wasVisible = DashboardWidgetRuntime_isVisible();
        if (!buildPage()) UiTheme::setVisible(root, false);
        else if (wasVisible) UiTheme::setVisible(root, true);
    }
    return result;
}

void DashboardWidgetRuntime_show() {
    if (owner == nullptr) return;
    if (!layoutReady) {
        DashboardLayout_makeClassic(activeLayout);
        layoutReady = true;
        activePage = activeLayout.defaultPage;
    }
    createRoot();
    if (pageHost == nullptr && !buildPage()) {
        UiTheme::setVisible(root, false);
        return;
    }
    UiTheme::setVisible(root, true);
}

void DashboardWidgetRuntime_hide() {
    UiTheme::setVisible(root, false);
}

void DashboardWidgetRuntime_destroy() {
    if (pageChangeScheduled) {
        lv_async_call_cancel(applyPendingPage, nullptr);
        pageChangeScheduled = false;
    }
    if (moveScheduled) {
        lv_async_call_cancel(applyPendingMove, nullptr);
        moveScheduled = false;
    }
    pendingPage = NO_PENDING_PAGE;
    dragActive = false;
    dragWidget = 0;
    pendingMoveWidget = 0;
    pendingMoveX = 0;
    pendingMoveY = 0;
    selectCallback = nullptr;
    moveCallback = nullptr;
    cleanupPage();
    if (pageIndicator != nullptr) {
        lv_obj_delete(pageIndicator);
        pageIndicator = nullptr;
    }
    if (root != nullptr) {
        lv_obj_delete(root);
        root = nullptr;
    }
}

bool DashboardWidgetRuntime_isVisible() {
    return root != nullptr && !lv_obj_has_flag(root, LV_OBJ_FLAG_HIDDEN);
}

uint8_t DashboardWidgetRuntime_page() { return activePage; }

uint8_t DashboardWidgetRuntime_pageCount() {
    return layoutReady ? activeLayout.pageCount : 0;
}

int8_t DashboardWidgetRuntime_focusedWidget() {
    if (focusedWidget < 0 || focusedWidget >= (int8_t)runtimeWidgetCount) {
        return -1;
    }
    return (int8_t)runtimeWidgets[focusedWidget].pageIndex;
}

bool DashboardWidgetRuntime_setFocusedWidget(uint8_t widgetIndex) {
    const int8_t runtimeIndex = runtimeIndexForPageIndex((int8_t)widgetIndex);
    if (runtimeIndex < 0) return false;
    setFocus(runtimeIndex);
    return true;
}

bool DashboardWidgetRuntime_setPage(uint8_t page) {
    if (!layoutReady || page >= activeLayout.pageCount) return false;
    if (page == activePage && pageHost != nullptr) return true;
    const uint8_t previousPage = activePage;
    activePage = page;
    if (root == nullptr || buildPage()) return true;
    activePage = previousPage;
    if (!buildPage()) UiTheme::setVisible(root, false);
    return false;
}

void DashboardWidgetRuntime_update(
    const DashboardWidgetRuntimeSnapshot &snapshot
) {
    if (!DashboardWidgetRuntime_isVisible()) return;
    for (uint8_t index = 0; index < runtimeWidgetCount; index++) {
        RuntimeWidget &widget = runtimeWidgets[index];
        if (widget.configuration == nullptr ||
            widget.configuration->type >= DASHBOARD_WIDGET_COUNT) continue;
        const RuntimeHandler &handler = HANDLERS[widget.configuration->type];
        if (handler.update != nullptr) handler.update(widget, snapshot);
    }
}

bool DashboardWidgetRuntime_handleNavigation(
    bool left,
    bool right,
    bool up,
    bool down,
    bool activate
) {
    if (!DashboardWidgetRuntime_isVisible() || !layoutReady) return false;
    if (activate) {
        return focusedWidget >= 0 && activateWidget((uint8_t)focusedWidget);
    }
    DashboardNavigationDirection direction;
    if (left) direction = DASHBOARD_NAV_LEFT;
    else if (right) direction = DASHBOARD_NAV_RIGHT;
    else if (up) direction = DASHBOARD_NAV_UP;
    else if (down) direction = DASHBOARD_NAV_DOWN;
    else return false;

    const DashboardPage &page = presentationPage;
    const int8_t focusedPageIndex = focusedWidget >= 0
        ? (int8_t)runtimeWidgets[focusedWidget].pageIndex : -1;
    const int8_t next = DashboardWidget_moveFocus(
        page, focusedPageIndex, direction);
    if (next >= 0) {
        const int8_t runtimeIndex = runtimeIndexForPageIndex(next);
        if (runtimeIndex >= 0) {
            setFocus(runtimeIndex);
            return true;
        }
    }
    if (activeLayout.pageCount > 1 && (left || right)) {
        const uint8_t pageIndex = right
            ? (activePage + 1U) % activeLayout.pageCount
            : (activePage + activeLayout.pageCount - 1U) %
                activeLayout.pageCount;
        return DashboardWidgetRuntime_setPage(pageIndex);
    }
    return false;
}

void DashboardWidgetRuntime_applyTheme() {
    if (root == nullptr) return;
    lv_obj_set_style_bg_color(root, UiTheme::background(), 0);
    lv_obj_set_style_bg_grad_color(root, UiTheme::backgroundBottom(), 0);
    lv_obj_set_style_bg_grad_dir(root, LV_GRAD_DIR_VER, 0);
    if (pageIndicator != nullptr) {
        lv_obj_set_style_text_color(pageIndicator, UiTheme::muted(), 0);
        lv_obj_set_style_bg_color(pageIndicator, UiTheme::surface(), 0);
    }
    for (uint8_t index = 0; index < runtimeWidgetCount; index++) {
        RuntimeWidget &widget = runtimeWidgets[index];
        stylePanel(widget, index == (uint8_t)focusedWidget);
        styleAvailability(widget, widget.availability);
        styleAttention(widget, widget.attention == 0xFF ? 0 : widget.attention);
        if (widget.title != nullptr) {
            lv_obj_set_style_text_color(widget.title, UiTheme::text(), 0);
        }
        if (widget.unit != nullptr) {
            lv_obj_set_style_text_color(widget.unit, UiTheme::muted(), 0);
        }
        if (widget.meter != nullptr) {
            lv_obj_set_style_bg_color(widget.meter,
                UiTheme::track(), LV_PART_MAIN);
            lv_obj_set_style_bg_color(widget.meter,
                UiTheme::accent(), LV_PART_INDICATOR);
        }
        if (widget.neutralMarker != nullptr) {
            lv_obj_set_style_bg_color(widget.neutralMarker,
                UiTheme::muted(), 0);
        }
        for (uint8_t channel = 0; channel < 12; channel++) {
            if (widget.channelBars[channel] != nullptr) {
                lv_obj_set_style_bg_color(widget.channelBars[channel],
                    UiTheme::track(), LV_PART_MAIN);
                lv_obj_set_style_bg_color(widget.channelBars[channel],
                    widget.channelConfigured[channel]
                        ? UiTheme::accent() : UiTheme::muted(),
                    LV_PART_INDICATOR);
            }
        }
    }
}
