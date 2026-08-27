#include "ModelTimer.h"

#include <Arduino.h>
#include <stdio.h>

#include "SharedState.h"
#include "StartupPreflight.h"

namespace {

struct TimerRuntime {
    ModelTimerConfig configuration;
    bool running = false;
    bool expired = false;
    bool autoStartArmed = true;
    int8_t buttonStartChannel = -1;
    bool buttonStateKnown = false;
    bool buttonWasHigh = false;
    uint32_t accumulatedMs = 0;
    uint32_t lastTickMs = 0;
};

TimerRuntime timers[MODEL_TIMER_COUNT];

bool validIndex(uint8_t index) {
    return index < MODEL_TIMER_COUNT;
}

void sanitize(ModelTimerConfig &configuration, uint8_t index) {
    if (
        configuration.mode < MODEL_TIMER_COUNT_UP ||
        configuration.mode > MODEL_TIMER_COUNT_DOWN
    ) {
        configuration.mode = index == 0
            ? MODEL_TIMER_COUNT_UP
            : MODEL_TIMER_COUNT_DOWN;
    }
    configuration.durationSeconds = (uint16_t)constrain(
        (int)configuration.durationSeconds,
        60,
        3600
    );
}

void start(uint8_t index) {
    TimerRuntime &timer = timers[index];
    timer.running = true;
    timer.expired = false;
    timer.autoStartArmed = false;
    timer.lastTickMs = millis();
}

bool validStartChannel(int8_t channel) {
    return channel >= 0 && channel < CRSF_CHANNEL_COUNT;
}

}  // namespace

void ModelTimer_begin() {
    ModelTimerConfig timer1;
    ModelTimerConfig timer2;
    timer2.mode = MODEL_TIMER_COUNT_DOWN;
    ModelConfig model;
    uint8_t index = 1;
    if (SharedState_getActiveModel(model, index, 0)) {
        timer1 = model.timer;
        timer2 = model.timer2;
    }
    int8_t timer1Start = -1;
    int8_t timer2Start = -1;
    if (SharedState_getActiveModel(model, index, 0)) {
        timer1Start = model.timerButtonStartChannel[0];
        timer2Start = model.timerButtonStartChannel[1];
    }
    ModelTimer_configure(
        timer1,
        timer2,
        timer1Start,
        timer2Start,
        true
    );
}

void ModelTimer_configure(
    const ModelTimerConfig &timer1,
    const ModelTimerConfig &timer2,
    int8_t timer1ButtonStartChannel,
    int8_t timer2ButtonStartChannel,
    bool resetSessions
) {
    const int8_t previousStartChannels[MODEL_TIMER_COUNT] = {
        timers[0].buttonStartChannel,
        timers[1].buttonStartChannel
    };
    timers[0].configuration = timer1;
    timers[1].configuration = timer2;
    sanitize(timers[0].configuration, 0);
    sanitize(timers[1].configuration, 1);
    timers[0].buttonStartChannel = validStartChannel(
        timer1ButtonStartChannel) ? timer1ButtonStartChannel : -1;
    timers[1].buttonStartChannel = validStartChannel(
        timer2ButtonStartChannel) ? timer2ButtonStartChannel : -1;
    timers[0].configuration.throttleAutoStart =
        timers[0].buttonStartChannel >= 0;
    timers[1].configuration.throttleAutoStart =
        timers[1].buttonStartChannel >= 0;
    for (uint8_t index = 0; index < MODEL_TIMER_COUNT; index++) {
        if (timers[index].buttonStartChannel != previousStartChannels[index]) {
            timers[index].buttonStateKnown = false;
            timers[index].buttonWasHigh = false;
        }
    }
    if (resetSessions) {
        ModelTimer_reset(0);
        ModelTimer_reset(1);
    }
}

void ModelTimer_update() {
    const uint32_t now = millis();
    bool needsChannels = false;
    for (uint8_t index = 0; index < MODEL_TIMER_COUNT; index++) {
        const TimerRuntime &timer = timers[index];
        needsChannels = needsChannels || (
            !timer.running && !timer.expired && timer.autoStartArmed &&
            validStartChannel(timer.buttonStartChannel)
        );
    }
    RcChannelState channels;
    const bool channelsReady = needsChannels &&
        StartupPreflight_isAccepted() &&
        SharedState_getRcSnapshot(channels, 0);

    for (uint8_t index = 0; index < MODEL_TIMER_COUNT; index++) {
        TimerRuntime &timer = timers[index];
        if (channelsReady && validStartChannel(timer.buttonStartChannel)) {
            const bool high = channels.channels[timer.buttonStartChannel] >
                CRSF_CHANNEL_MID + 100;
            if (!timer.buttonStateKnown) {
                // Establish the boot/reset baseline. An already-held switch
                // must be released before it can start a timer.
                timer.buttonWasHigh = high;
                timer.buttonStateKnown = true;
            } else {
                const bool risingEdge = high && !timer.buttonWasHigh;
                timer.buttonWasHigh = high;
                if (!timer.running && !timer.expired &&
                    timer.autoStartArmed && risingEdge) {
                    start(index);
                }
            }
        }
        if (!timer.running) continue;
        timer.accumulatedMs += now - timer.lastTickMs;
        timer.lastTickMs = now;
        if (
            timer.configuration.mode == MODEL_TIMER_COUNT_DOWN &&
            timer.accumulatedMs >=
                (uint32_t)timer.configuration.durationSeconds * 1000UL
        ) {
            timer.accumulatedMs =
                (uint32_t)timer.configuration.durationSeconds * 1000UL;
            timer.running = false;
            timer.expired = true;
        }
    }
}

void ModelTimer_toggle(uint8_t index) {
    if (!validIndex(index)) return;
    ModelTimer_update();
    TimerRuntime &timer = timers[index];
    if (timer.expired) ModelTimer_reset(index);
    if (timer.running) timer.running = false;
    else start(index);
}

void ModelTimer_reset(uint8_t index) {
    if (!validIndex(index)) return;
    TimerRuntime &timer = timers[index];
    timer.running = false;
    timer.expired = false;
    timer.autoStartArmed = true;
    timer.buttonStateKnown = false;
    timer.buttonWasHigh = false;
    timer.accumulatedMs = 0;
    timer.lastTickMs = millis();
}

ModelTimerSnapshot ModelTimer_snapshot(uint8_t index) {
    ModelTimerSnapshot result;
    if (!validIndex(index)) return result;
    const TimerRuntime &timer = timers[index];
    result.mode = timer.configuration.mode;
    result.running = timer.running;
    result.expired = timer.expired;
    result.throttleAutoStart = timer.configuration.throttleAutoStart;
    result.buttonStartChannel = timer.buttonStartChannel;
    result.elapsedSeconds = timer.accumulatedMs / 1000UL;
    result.configuredDurationSeconds = timer.configuration.durationSeconds;
    if (timer.configuration.mode == MODEL_TIMER_COUNT_DOWN) {
        result.displaySeconds =
            result.elapsedSeconds >= timer.configuration.durationSeconds
                ? 0
                : timer.configuration.durationSeconds - result.elapsedSeconds;
    } else {
        result.displaySeconds = result.elapsedSeconds;
    }
    return result;
}

void ModelTimer_format(uint8_t index, char *out, size_t outSize) {
    if (out == nullptr || outSize == 0) return;
    const uint32_t seconds = min(
        ModelTimer_snapshot(index).displaySeconds,
        99UL * 60UL + 59UL
    );
    snprintf(
        out,
        outSize,
        "%02lu:%02lu",
        (unsigned long)(seconds / 60UL),
        (unsigned long)(seconds % 60UL)
    );
}
