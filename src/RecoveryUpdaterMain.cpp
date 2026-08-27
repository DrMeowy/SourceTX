#include "Config.h"

#if SOURCETX_RECOVERY_UPDATER

#include <Arduino.h>

#include "CoreHardwareSettings.h"
#include "DisplayOrientation.h"
#include "Debug.h"
#include "RecoveryUpdateUi.h"
#include "SourceTxStorage.h"

SET_LOOP_TASK_STACK_SIZE(UI_TASK_STACK_BYTES);

void setup() {
    DEBUG_BEGIN(115200);
    delay(80);
    DEBUG_PRINTLN("[RECOVERY] SourceTX Update Mode starting");
    SourceTxStorage_begin();
    CoreHardwareSettings_begin();
    DisplayOrientation_begin();
    if (!RecoveryUpdateUi_begin()) {
        DEBUG_PRINTLN("[RECOVERY] Display initialization failed");
    }
}

void loop() {
    RecoveryUpdateUi_update();
    delay(UI_LOOP_DELAY_MS);
}

#endif
