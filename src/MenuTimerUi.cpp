#include "MenuTimerUi.h"

#include "ModelTimer.h"
#include "UiManager.h"

namespace {

ModelTimerSnapshot previous[MODEL_TIMER_COUNT];
bool initialized = false;

bool changed(
    const ModelTimerSnapshot &before,
    const ModelTimerSnapshot &after
) {
    return
        before.mode != after.mode ||
        before.running != after.running ||
        before.expired != after.expired ||
        before.throttleAutoStart != after.throttleAutoStart ||
        before.buttonStartChannel != after.buttonStartChannel ||
        before.elapsedSeconds != after.elapsedSeconds ||
        before.displaySeconds != after.displaySeconds ||
        before.configuredDurationSeconds != after.configuredDurationSeconds;
}

}  // namespace

void MenuTimerUi_update() {
    for (uint8_t index = 0; index < MODEL_TIMER_COUNT; index++) {
        const ModelTimerSnapshot timer = ModelTimer_snapshot(index);
        if (!initialized || changed(previous[index], timer)) {
            previous[index] = timer;
            UiManager_setDashboardTimer(index, timer);
        }
    }
    initialized = true;
}
