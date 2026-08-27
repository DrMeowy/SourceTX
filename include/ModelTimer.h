#ifndef MODEL_TIMER_H
#define MODEL_TIMER_H

#include <stdint.h>

#include "Types.h"

struct ModelTimerSnapshot {
    ModelTimerMode mode = MODEL_TIMER_COUNT_UP;
    bool running = false;
    bool expired = false;
    bool throttleAutoStart = false;
    int8_t buttonStartChannel = -1;
    uint32_t elapsedSeconds = 0;
    uint32_t displaySeconds = 0;
    uint16_t configuredDurationSeconds = 300;
};

constexpr uint8_t MODEL_TIMER_COUNT = 2;

void ModelTimer_begin();
void ModelTimer_configure(
    const ModelTimerConfig &timer1,
    const ModelTimerConfig &timer2,
    int8_t timer1ButtonStartChannel,
    int8_t timer2ButtonStartChannel,
    bool resetSessions
);
void ModelTimer_update();
void ModelTimer_toggle(uint8_t index);
void ModelTimer_reset(uint8_t index);
ModelTimerSnapshot ModelTimer_snapshot(uint8_t index);
void ModelTimer_format(uint8_t index, char *out, size_t outSize);

#endif
