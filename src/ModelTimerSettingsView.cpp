#include "ModelTimerSettingsView.h"

#include <stdio.h>

#include "ModelTimer.h"
#include "UiManager.h"

namespace {

const UiValueEditorActions VALUE_ACTIONS = {"-", "", "+"};

const char *modeName(ModelTimerMode mode) {
    return mode == MODEL_TIMER_COUNT_DOWN ? "COUNT DOWN" : "COUNT UP";
}

void formatDuration(uint16_t seconds, char *out, size_t outSize) {
    snprintf(out, outSize, "%02u:%02u", seconds / 60, seconds % 60);
}

const ModelTimerConfig &timerConfig(const ModelConfig &model, uint8_t index) {
    return index == 0 ? model.timer : model.timer2;
}

}  // namespace

void ModelTimerSettingsView_show(const ModelConfig &model, int selected) {
    static char labels[8][46];
    static const char *items[8];
    for (uint8_t timerIndex = 0; timerIndex < MODEL_TIMER_COUNT; timerIndex++) {
        const ModelTimerConfig &timer = timerConfig(model, timerIndex);
        char duration[12];
        formatDuration(timer.durationSeconds, duration, sizeof(duration));
        const int base = timerIndex * 4;
        snprintf(labels[base], sizeof(labels[base]), "T%u MODE  %s",
            timerIndex + 1, modeName(timer.mode));
        snprintf(labels[base + 1], sizeof(labels[base + 1]),
            "T%u DURATION  %s", timerIndex + 1, duration);
        snprintf(labels[base + 2], sizeof(labels[base + 2]),
            "T%u THROTTLE START  %s", timerIndex + 1,
            timer.throttleAutoStart ? "ON" : "OFF");
        snprintf(labels[base + 3], sizeof(labels[base + 3]),
            "RESET TIMER %u SESSION", timerIndex + 1);
    }
    for (int index = 0; index < 8; index++) items[index] = labels[index];

    const ModelTimerSnapshot timer1 = ModelTimer_snapshot(0);
    const ModelTimerSnapshot timer2 = ModelTimer_snapshot(1);
    char subtitle[42];
    snprintf(
        subtitle,
        sizeof(subtitle),
        "T1 %s  /  T2 %s",
        timer1.running ? "RUN" : (timer1.expired ? "DONE" : "READY"),
        timer2.running ? "RUN" : (timer2.expired ? "DONE" : "READY")
    );
    UiManager_showMenuList(
        "MODEL TIMERS",
        subtitle,
        items,
        8,
        selected,
        "INDEPENDENT TIMER 1 / TIMER 2"
    );
}

void ModelTimerSettingsView_showValue(
    const ModelConfig &model,
    uint8_t timerIndex,
    ModelTimerValueKind kind
) {
    const ModelTimerConfig &timer = timerConfig(model, timerIndex);
    char title[20];
    char label[28];
    char value[28];
    snprintf(title, sizeof(title), "TIMER %u", timerIndex + 1);
    if (kind == MODEL_TIMER_VALUE_MODE) {
        snprintf(label, sizeof(label), "MODE");
        snprintf(value, sizeof(value), "%s", modeName(timer.mode));
    } else if (kind == MODEL_TIMER_VALUE_DURATION) {
        snprintf(label, sizeof(label), "DURATION");
        formatDuration(timer.durationSeconds, value, sizeof(value));
    } else if (kind == MODEL_TIMER_VALUE_AUTO_START) {
        snprintf(label, sizeof(label), "THROTTLE START");
        snprintf(value, sizeof(value), "%s",
            timer.throttleAutoStart ? "ON" : "OFF");
    } else {
        snprintf(label, sizeof(label), "TIMER");
        snprintf(value, sizeof(value), "---");
    }
    const UiValueEditorField field = {label, value, 0, false};
    UiManager_showValueEditor(
        title,
        "ACTIVE MODEL",
        &field,
        1,
        0,
        VALUE_ACTIONS
    );
}
