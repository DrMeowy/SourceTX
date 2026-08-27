#include "DashboardLayoutValidation.h"

#include <stdio.h>
#include <string.h>

#include "Config.h"
#include "DashboardWidgetRegistry.h"

namespace {

const char *const CUSTOM_PAGE_NAMES[DASHBOARD_MAX_CUSTOM_PAGES] = {
    "CUSTOM 1", "CUSTOM 2", "CUSTOM 3"
};

constexpr uint8_t CUSTOM_MASK =
    (1U << DASHBOARD_MAX_CUSTOM_PAGES) - 1U;

constexpr uint8_t OLD_CLASSIC_GEOMETRY[7][4] = {
    {4, 2, 69, 114},
    {76, 2, 38, 60},
    {117, 2, 38, 60},
    {157, 2, 38, 60},
    {198, 2, 38, 29},
    {198, 33, 38, 29},
    {76, 64, 160, 52}
};

constexpr uint8_t CLASSIC_GEOMETRY[7][4] = {
    {4, 2, 68, 114},
    {75, 2, 38, 60},
    {116, 2, 38, 60},
    {157, 2, 38, 60},
    {198, 2, 38, 29},
    {198, 33, 38, 29},
    {75, 64, 161, 52}
};

uint8_t customBit(uint8_t pageIndex) {
    return pageIndex == 0 || pageIndex >= DASHBOARD_MAX_PAGES
        ? 0 : (uint8_t)(1U << (pageIndex - 1U));
}

uint8_t derivedPageCount(uint8_t mask) {
    for (int index = DASHBOARD_MAX_PAGES - 1; index >= 1; index--) {
        if ((mask & customBit((uint8_t)index)) != 0) {
            return (uint8_t)index + 1U;
        }
    }
    return 1;
}

DashboardWidget widget(
    uint8_t id,
    DashboardWidgetType type,
    DashboardDataSource source,
    DashboardActionType action,
    uint8_t x,
    uint8_t y,
    uint8_t width,
    uint8_t height,
    const char *title
) {
    DashboardWidget result;
    result.id = id;
    result.type = type;
    result.source = source;
    result.action = action;
    result.x = x;
    result.y = y;
    result.width = width;
    result.height = height;
    if (title != nullptr) {
        const size_t length = strnlen(title, sizeof(result.title) - 1);
        memcpy(result.title, title, length);
        result.title[length] = '\0';
    }
    return result;
}

bool requiresSource(DashboardWidgetType type) {
    return type == DASHBOARD_WIDGET_VALUE ||
        type == DASHBOARD_WIDGET_GAUGE ||
        type == DASHBOARD_WIDGET_TIMER ||
        type == DASHBOARD_WIDGET_LAP ||
        type == DASHBOARD_WIDGET_STATUS ||
        type == DASHBOARD_WIDGET_CHANNEL;
}

bool overlaps(const DashboardWidget &left, const DashboardWidget &right) {
    return left.x < right.x + right.width &&
        left.x + left.width > right.x &&
        left.y < right.y + right.height &&
        left.y + left.height > right.y;
}

bool overlapsKept(
    const DashboardWidget &candidate,
    const DashboardWidget *kept,
    uint8_t keptCount
) {
    for (uint8_t index = 0; index < keptCount; index++) {
        if (overlaps(candidate, kept[index])) return true;
    }
    return false;
}

bool findOpenPosition(
    DashboardWidget &candidate,
    const DashboardWidget *kept,
    uint8_t keptCount
) {
    for (uint8_t y = 0;
         y + candidate.height <= DASHBOARD_GRID_ROWS;
         y++) {
        for (uint8_t x = 0;
             x + candidate.width <= DASHBOARD_GRID_COLUMNS;
             x++) {
            candidate.x = x;
            candidate.y = y;
            if (!overlapsKept(candidate, kept, keptCount)) return true;
        }
    }
    return false;
}

bool validWidgetKind(const DashboardWidget &candidate) {
    if (candidate.type == DASHBOARD_WIDGET_NONE ||
        candidate.type == DASHBOARD_WIDGET_RESERVED_11 ||
        candidate.type >= DASHBOARD_WIDGET_COUNT ||
        candidate.source == DASHBOARD_SOURCE_RESERVED_30 ||
        candidate.source >= DASHBOARD_SOURCE_COUNT ||
        candidate.action >= DASHBOARD_ACTION_COUNT ||
        candidate.style >= DASHBOARD_STYLE_COUNT) {
        return false;
    }
    if (candidate.width == 0 || candidate.height == 0) return false;
    if (requiresSource(candidate.type) &&
        candidate.source == DASHBOARD_SOURCE_NONE) {
        return false;
    }
    if (candidate.type == DASHBOARD_WIDGET_SHORTCUT &&
        candidate.action == DASHBOARD_ACTION_NONE) {
        return false;
    }
    return true;
}

bool normalizeGeometry(DashboardWidget &candidate) {
    bool changed = false;
    const DashboardWidgetDefinition *definition =
        DashboardWidget_definition(candidate.type);
    const uint8_t minimumWidth = DashboardWidget_minimumWidth(candidate);
    const uint8_t minimumHeight = definition != nullptr
        ? definition->minimumHeight : DASHBOARD_GRID_MIN_WIDGET_HEIGHT;
    const uint8_t maximumWidth = definition != nullptr
        ? definition->maximumWidth : DASHBOARD_GRID_COLUMNS;
    const uint8_t maximumHeight = definition != nullptr
        ? definition->maximumHeight : DASHBOARD_GRID_ROWS;
    if (candidate.width < minimumWidth) {
        candidate.width = minimumWidth;
        changed = true;
    }
    if (candidate.height < minimumHeight) {
        candidate.height = minimumHeight;
        changed = true;
    }
    if (candidate.width > maximumWidth) {
        candidate.width = maximumWidth;
        changed = true;
    }
    if (candidate.height > maximumHeight) {
        candidate.height = maximumHeight;
        changed = true;
    }
    const uint8_t maximumX = DASHBOARD_GRID_COLUMNS - candidate.width;
    const uint8_t maximumY = DASHBOARD_GRID_ROWS - candidate.height;
    if (candidate.x > maximumX) {
        candidate.x = maximumX;
        changed = true;
    }
    if (candidate.y > maximumY) {
        candidate.y = maximumY;
        changed = true;
    }
    return changed;
}

bool normalizeOption(DashboardWidget &candidate) {
    if (candidate.type == DASHBOARD_WIDGET_CHANNEL_MONITOR) {
        const uint8_t normalized = DashboardWidget_channelCount(candidate);
        if (candidate.option == normalized) return false;
        candidate.option = normalized;
        return true;
    }
    if ((candidate.source == DASHBOARD_SOURCE_OUTPUT_CHANNEL ||
         candidate.source == DASHBOARD_SOURCE_DIGITAL_TRIM) &&
        candidate.option >= CRSF_CHANNEL_COUNT) {
        candidate.option = 0;
        return true;
    }
    return false;
}

bool terminateText(char *text, size_t capacity) {
    if (memchr(text, '\0', capacity) != nullptr) return false;
    text[capacity - 1] = '\0';
    return true;
}

bool zeroReserved(DashboardWidget &candidate) {
    static const uint8_t ZERO[sizeof(candidate.reserved)] = {0};
    if (memcmp(candidate.reserved, ZERO, sizeof(ZERO)) == 0) return false;
    memset(candidate.reserved, 0, sizeof(candidate.reserved));
    return true;
}

uint8_t nextFreeId(const DashboardWidget *widgets, uint8_t count) {
    for (uint8_t candidate = 1; candidate != 0; candidate++) {
        bool used = false;
        for (uint8_t index = 0; index < count; index++) {
            if (widgets[index].id == candidate) {
                used = true;
                break;
            }
        }
        if (!used) return candidate;
    }
    return 1;
}

bool idAlreadyUsed(
    uint8_t id,
    const DashboardWidget *widgets,
    uint8_t count
) {
    if (id == 0) return true;
    for (uint8_t index = 0; index < count; index++) {
        if (widgets[index].id == id) return true;
    }
    return false;
}

bool geometryBefore(
    const DashboardWidget &left,
    const DashboardWidget &right
) {
    if (left.y != right.y) return left.y < right.y;
    if (left.x != right.x) return left.x < right.x;
    return left.id < right.id;
}

bool rebuildFocusOrder(DashboardPage &page) {
    bool changed = false;
    bool assigned[DASHBOARD_MAX_WIDGETS_PER_PAGE] = {false};
    for (uint8_t order = 0; order < page.widgetCount; order++) {
        int selected = -1;
        for (uint8_t index = 0; index < page.widgetCount; index++) {
            if (assigned[index]) continue;
            if (selected < 0 || geometryBefore(
                    page.widgets[index], page.widgets[selected])) {
                selected = index;
            }
        }
        if (selected < 0) break;
        assigned[selected] = true;
        if (page.widgets[selected].focusOrder != order) {
            page.widgets[selected].focusOrder = order;
            changed = true;
        }
    }
    return changed;
}

bool normalizeClassicGeometry(DashboardPage &page) {
    if (page.widgetCount != 7) return false;
    for (uint8_t index = 0; index < page.widgetCount; index++) {
        const DashboardWidget &candidate = page.widgets[index];
        if (candidate.x != OLD_CLASSIC_GEOMETRY[index][0] ||
            candidate.y != OLD_CLASSIC_GEOMETRY[index][1] ||
            candidate.width != OLD_CLASSIC_GEOMETRY[index][2] ||
            candidate.height != OLD_CLASSIC_GEOMETRY[index][3]) {
            return false;
        }
    }
    for (uint8_t index = 0; index < page.widgetCount; index++) {
        DashboardWidget &candidate = page.widgets[index];
        candidate.x = CLASSIC_GEOMETRY[index][0];
        candidate.y = CLASSIC_GEOMETRY[index][1];
        candidate.width = CLASSIC_GEOMETRY[index][2];
        candidate.height = CLASSIC_GEOMETRY[index][3];
    }
    return true;
}

bool normalizePage(DashboardPage &page) {
    bool changed = normalizeClassicGeometry(page);
    changed = terminateText(page.title, sizeof(page.title)) || changed;
    if (page.reserved[0] != 0 || page.reserved[1] != 0) {
        memset(page.reserved, 0, sizeof(page.reserved));
        changed = true;
    }

    uint8_t sourceCount = page.widgetCount;
    if (sourceCount > DASHBOARD_MAX_WIDGETS_PER_PAGE) {
        sourceCount = DASHBOARD_MAX_WIDGETS_PER_PAGE;
        changed = true;
    }

    DashboardWidget kept[DASHBOARD_MAX_WIDGETS_PER_PAGE] = {};
    uint8_t keptCount = 0;
    for (uint8_t index = 0; index < sourceCount; index++) {
        DashboardWidget candidate = page.widgets[index];
        if (!validWidgetKind(candidate)) {
            changed = true;
            continue;
        }
        changed = terminateText(candidate.title, sizeof(candidate.title)) ||
            changed;
        changed = zeroReserved(candidate) || changed;
        const uint8_t validFlags = candidate.flags &
            DASHBOARD_WIDGET_FLAG_MASK;
        if (candidate.flags != validFlags) {
            candidate.flags = validFlags;
            changed = true;
        }
        if (!requiresSource(candidate.type) &&
            candidate.source != DASHBOARD_SOURCE_NONE) {
            candidate.source = DASHBOARD_SOURCE_NONE;
            changed = true;
        }
        changed = normalizeOption(candidate) || changed;
        changed = normalizeGeometry(candidate) || changed;

        if (idAlreadyUsed(candidate.id, kept, keptCount)) {
            candidate.id = nextFreeId(kept, keptCount);
            changed = true;
        }
        if (overlapsKept(candidate, kept, keptCount)) {
            if (!findOpenPosition(candidate, kept, keptCount)) {
                changed = true;
                continue;
            }
            changed = true;
        }
        kept[keptCount++] = candidate;
    }

    if (page.widgetCount != keptCount ||
        memcmp(page.widgets, kept, sizeof(kept)) != 0) {
        memcpy(page.widgets, kept, sizeof(kept));
        page.widgetCount = keptCount;
        changed = true;
    }
    changed = rebuildFocusOrder(page) || changed;
    return changed;
}

}  // namespace

void DashboardLayout_makeClassic(DashboardLayoutSchema1 &layout) {
    layout = DashboardLayoutSchema1();
    DashboardPage &page = layout.pages[0];
    strncpy(page.title, "CLASSIC", sizeof(page.title) - 1);
    page.widgetCount = 7;
    page.widgets[0] = widget(
        1, DASHBOARD_WIDGET_MODEL, DASHBOARD_SOURCE_NONE,
        DASHBOARD_ACTION_MODEL_SELECT, 4, 2, 68, 114, "MODEL");
    page.widgets[1] = widget(
        2, DASHBOARD_WIDGET_BATTERY_SUMMARY, DASHBOARD_SOURCE_NONE,
        DASHBOARD_ACTION_RX_POWER, 75, 2, 38, 60, "BATTERY");
    page.widgets[2] = widget(
        3, DASHBOARD_WIDGET_SIGNAL_SUMMARY, DASHBOARD_SOURCE_NONE,
        DASHBOARD_ACTION_TELEMETRY, 116, 2, 38, 60, "SIGNAL");
    page.widgets[3] = widget(
        4, DASHBOARD_WIDGET_RF_SUMMARY, DASHBOARD_SOURCE_NONE,
        DASHBOARD_ACTION_TELEMETRY, 157, 2, 38, 60, "TX");
    page.widgets[4] = widget(
        5, DASHBOARD_WIDGET_TIMER, DASHBOARD_SOURCE_TIMER_1,
        DASHBOARD_ACTION_TIMER_1, 198, 2, 38, 29, "TIMER 1");
    page.widgets[5] = widget(
        6, DASHBOARD_WIDGET_TIMER, DASHBOARD_SOURCE_TIMER_2,
        DASHBOARD_ACTION_TIMER_2, 198, 33, 38, 29, "TIMER 2");
    page.widgets[6] = widget(
        7, DASHBOARD_WIDGET_CHANNEL_MONITOR, DASHBOARD_SOURCE_NONE,
        DASHBOARD_ACTION_CHANNEL_MONITOR, 75, 64, 161, 52, "CHANNELS");
    page.widgets[6].option = 12;
    rebuildFocusOrder(page);
}

uint8_t DashboardLayout_customCount(const DashboardLayoutSchema1 &layout) {
    uint8_t mask = layout.customEnabledMask & CUSTOM_MASK;
    uint8_t count = 0;
    while (mask != 0) {
        count += mask & 1U;
        mask >>= 1U;
    }
    return count;
}

bool DashboardLayout_isPageEnabled(
    const DashboardLayoutSchema1 &layout,
    uint8_t pageIndex
) {
    if (pageIndex == DASHBOARD_CLASSIC_PAGE_INDEX) return true;
    return pageIndex < DASHBOARD_MAX_PAGES &&
        (layout.customEnabledMask & customBit(pageIndex)) != 0;
}

bool DashboardLayout_addCustom(
    DashboardLayoutSchema1 &layout,
    uint8_t *outPageIndex
) {
    if (DashboardLayout_validateAndRepair(layout) ==
        DASHBOARD_LAYOUT_UNSUPPORTED_SCHEMA) return false;
    uint8_t pageIndex = 0;
    for (uint8_t index = 1; index < DASHBOARD_MAX_PAGES; index++) {
        if (!DashboardLayout_isPageEnabled(layout, index)) {
            pageIndex = index;
            break;
        }
    }
    if (pageIndex == 0) return false;

    DashboardLayoutSchema1 classic;
    DashboardLayout_makeClassic(classic);
    DashboardPage &page = layout.pages[pageIndex];
    page = classic.pages[DASHBOARD_CLASSIC_PAGE_INDEX];
    strncpy(page.title, CUSTOM_PAGE_NAMES[pageIndex - 1],
        sizeof(page.title) - 1);
    layout.customEnabledMask |= customBit(pageIndex);
    layout.pageCount = derivedPageCount(layout.customEnabledMask);
    if (outPageIndex != nullptr) *outPageIndex = pageIndex;
    return true;
}

bool DashboardLayout_removeCustom(
    DashboardLayoutSchema1 &layout,
    uint8_t pageIndex
) {
    if (DashboardLayout_validateAndRepair(layout) ==
        DASHBOARD_LAYOUT_UNSUPPORTED_SCHEMA) return false;
    if (pageIndex == DASHBOARD_CLASSIC_PAGE_INDEX ||
        !DashboardLayout_isPageEnabled(layout, pageIndex)) return false;

    layout.pages[pageIndex] = DashboardPage();
    layout.customEnabledMask &= (uint8_t)~customBit(pageIndex);
    layout.pageCount = derivedPageCount(layout.customEnabledMask);
    if (layout.defaultPage == pageIndex) {
        layout.defaultPage = DASHBOARD_CLASSIC_PAGE_INDEX;
    }
    return true;
}

DashboardLayoutValidationResult DashboardLayout_validateAndRepair(
    DashboardLayoutSchema1 &layout
) {
    if (layout.schemaVersion != DASHBOARD_SCHEMA_VERSION) {
        return DASHBOARD_LAYOUT_UNSUPPORTED_SCHEMA;
    }

    bool changed = false;
    uint8_t mask = layout.customEnabledMask & CUSTOM_MASK;
    if (mask != layout.customEnabledMask) changed = true;
    if (mask == 0 && layout.pageCount > 1) {
        const uint8_t oldCount = layout.pageCount > DASHBOARD_MAX_PAGES
            ? DASHBOARD_MAX_PAGES : layout.pageCount;
        for (uint8_t index = 1; index < oldCount; index++) {
            if (layout.pages[index].widgetCount > 0) mask |= customBit(index);
        }
        if (mask != 0) changed = true;
    }

    DashboardPage classic = layout.pages[DASHBOARD_CLASSIC_PAGE_INDEX];
    changed = normalizePage(classic) || changed;
    if (classic.widgetCount == 0) {
        DashboardLayout_makeClassic(layout);
        return DASHBOARD_LAYOUT_RESET_TO_CLASSIC;
    }
    if (memcmp(&layout.pages[0], &classic, sizeof(classic)) != 0) {
        layout.pages[0] = classic;
        changed = true;
    }

    for (uint8_t index = 1; index < DASHBOARD_MAX_PAGES; index++) {
        const uint8_t bit = customBit(index);
        if ((mask & bit) == 0) {
            const DashboardPage empty;
            if (memcmp(&layout.pages[index], &empty, sizeof(empty)) != 0) {
                layout.pages[index] = empty;
                changed = true;
            }
            continue;
        }
        DashboardPage page = layout.pages[index];
        changed = normalizePage(page) || changed;
        if (page.widgetCount == 0) {
            mask &= (uint8_t)~bit;
            layout.pages[index] = DashboardPage();
            changed = true;
            continue;
        }
        if (strncmp(page.title, CUSTOM_PAGE_NAMES[index - 1],
                sizeof(page.title)) != 0) {
            memset(page.title, 0, sizeof(page.title));
            strncpy(page.title, CUSTOM_PAGE_NAMES[index - 1],
                sizeof(page.title) - 1);
            changed = true;
        }
        if (memcmp(&layout.pages[index], &page, sizeof(page)) != 0) {
            layout.pages[index] = page;
            changed = true;
        }
    }

    const uint8_t pageCount = derivedPageCount(mask);
    if (layout.pageCount != pageCount) {
        layout.pageCount = pageCount;
        changed = true;
    }
    if (layout.customEnabledMask != mask) {
        layout.customEnabledMask = mask;
        changed = true;
    }
    if (!DashboardLayout_isPageEnabled(layout, layout.defaultPage)) {
        layout.defaultPage = 0;
        changed = true;
    }
    return changed ? DASHBOARD_LAYOUT_REPAIRED : DASHBOARD_LAYOUT_VALID;
}

DashboardLayoutValidationResult DashboardLayout_loadOrDefault(
    DashboardLayoutSchema1 &layout
) {
    const DashboardLayoutValidationResult result =
        DashboardLayout_validateAndRepair(layout);
    if (result != DASHBOARD_LAYOUT_UNSUPPORTED_SCHEMA) return result;
    DashboardLayout_makeClassic(layout);
    return DASHBOARD_LAYOUT_RESET_TO_CLASSIC;
}

DashboardLayoutValidationResult DashboardLayout_decode(
    const void *bytes,
    size_t length,
    DashboardLayoutSchema1 &layout
) {
    if (bytes == nullptr || length != sizeof(DashboardLayoutSchema1)) {
        return DASHBOARD_LAYOUT_INVALID_LENGTH;
    }
    DashboardLayoutSchema1 candidate;
    memcpy(&candidate, bytes, sizeof(candidate));
    const DashboardLayoutValidationResult result =
        DashboardLayout_validateAndRepair(candidate);
    if (result == DASHBOARD_LAYOUT_UNSUPPORTED_SCHEMA) return result;
    layout = candidate;
    return result;
}
