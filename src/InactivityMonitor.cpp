#include "InactivityMonitor.h"

#include <Arduino.h>
#include <string.h>

#include "SharedState.h"

namespace {

uint8_t timeoutMinutes = 10;
uint32_t lastActivityMs = 0;
int lastInputs[RADIO_INPUT_SLOT_COUNT] = {0};
bool haveControls = false;
bool warning = false;

}  // namespace

void InactivityMonitor_begin(const TransmitterSettings &settings) {
    haveControls = false;
    warning = false;
    InactivityMonitor_configure(settings);
}

void InactivityMonitor_configure(const TransmitterSettings &settings) {
    timeoutMinutes = settings.inactivityAlarmMinutes;
    InactivityMonitor_noteActivity();
}

void InactivityMonitor_noteActivity() {
    lastActivityMs = millis();
    warning = false;
}

void InactivityMonitor_update() {
    RcChannelState channels;
    if (SharedState_getRcSnapshot(channels, 0)) {
        if (!haveControls) {
            memcpy(
                lastInputs,
                channels.filteredInputs,
                sizeof(lastInputs)
            );
            haveControls = true;
        } else {
            bool moved = false;
            for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
                if (abs(channels.filteredInputs[slot] - lastInputs[slot]) >= 20) {
                    moved = true;
                }
                lastInputs[slot] = channels.filteredInputs[slot];
            }
            if (moved) InactivityMonitor_noteActivity();
        }
    }

    if (timeoutMinutes == 0) {
        warning = false;
        return;
    }
    const uint32_t timeoutMs = (uint32_t)timeoutMinutes * 60000UL;
    warning = millis() - lastActivityMs >= timeoutMs;
}

bool InactivityMonitor_warningActive() {
    return warning;
}
