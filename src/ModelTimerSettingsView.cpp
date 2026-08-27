#include "ModelTimerSettingsView.h"

#include <stdio.h>

#include "ModelManager.h"
#include "ModelTimer.h"
#include "RadioInputMap.h"
#include "UiManager.h"
#include "UiTabbedMenuView.h"

namespace {

const ModelTimerConfig &timerConfig(const ModelConfig &model, uint8_t index) {
    return index == 0 ? model.timer : model.timer2;
}

const char *durationOptions() {
    static char options[480] = "";
    if (options[0] != '\0') return options;
    size_t used = 0;
    for (uint8_t minute = 1; minute <= 60; minute++) {
        const int written = snprintf(
            options + used,
            sizeof(options) - used,
            "%s%02u:00",
            minute == 1 ? "" : "\n",
            minute
        );
        if (written < 0 || (size_t)written >= sizeof(options) - used) break;
        used += (size_t)written;
    }
    return options;
}

const char *channelOptions(const ModelConfig &model) {
    static char options[640];
    const RadioControlSettings controls =
        ModelManager_getRadioControlSettings();
    size_t used = (size_t)snprintf(options, sizeof(options), "OFF");
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        const int8_t slot =
            RadioInputMap_sourceToSlot(model.channels[channel].source);
        const char *role = slot >= 0
            ? RadioInputMap_functionName(controls.inputs[slot].function)
            : "UNASSIGNED";
        const int written = snprintf(
            options + used,
            sizeof(options) - used,
            "\nCH%02u  %s",
            channel + 1,
            role
        );
        if (written < 0 || (size_t)written >= sizeof(options) - used) break;
        used += (size_t)written;
    }
    return options;
}

}  // namespace

void ModelTimerSettingsView_show(
    const ModelConfig &model,
    bool timerAlertsEnabled,
    uint8_t timerIndex,
    int selectedRow
) {
    timerIndex = timerIndex < MODEL_TIMER_COUNT ? timerIndex : 0;
    const ModelTimerConfig &timer = timerConfig(model, timerIndex);
    static const char *const tabs[MODEL_TIMER_COUNT] = {
        "TIMER 1", "TIMER 2"
    };
    static const char *const items[] = {
        "TIMER MODE",
        "TIMER DURATION",
        "START SOURCE",
        "TIMER ALERTS",
        "RESET TIMER SESSION"
    };
    const ModelTimerSnapshot runtime = ModelTimer_snapshot(timerIndex);
    const UiInlineDropdownSpec dropdowns[] = {
        {
            0,
            "COUNT UP\nCOUNT DOWN",
            timer.mode == MODEL_TIMER_COUNT_DOWN ? 1 : 0,
            UI_TIMER_DROPDOWN_MODE_BASE,
            170
        },
        {
            1,
            durationOptions(),
            constrain((int)timer.durationSeconds / 60 - 1, 0, 59),
            UI_TIMER_DROPDOWN_DURATION_BASE,
            150
        },
        {
            2,
            channelOptions(model),
            constrain((int)model.timerButtonStartChannel[timerIndex] + 1,
                0, CRSF_CHANNEL_COUNT),
            UI_TIMER_DROPDOWN_START_BASE,
            150
        },
        {
            3,
            "OFF\nON",
            timerAlertsEnabled ? 1 : 0,
            UI_TIMER_DROPDOWN_ALERT_BASE,
            120
        }
    };
    const char *status = runtime.running
        ? "RUNNING"
        : (runtime.expired ? "COMPLETE" : "STOPPED");
    UiManager_showTabbedMenuWithDropdowns(
        "TIMER SETTINGS",
        tabs,
        MODEL_TIMER_COUNT,
        timerIndex,
        runtime.running ? timerIndex : -1,
        items,
        5,
        selectedRow,
        status,
        dropdowns,
        4
    );
}

bool ModelTimerSettingsView_openInlineDropdown(int row) {
    return UiTabbedMenuView_openDropdownForItem(row);
}
