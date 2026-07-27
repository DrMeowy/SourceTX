#include <Arduino.h>
#include <lvgl.h>

// ==========================================================
// PROJECT INCLUDES
// ==========================================================

#include "Config.h"
#include "Debug.h"
#include "FirmwareInfo.h"
#include "BootDiagnostics.h"

#include "SharedState.h"
#include "InputManager.h"
#include "ChannelManager.h"
#include "CrsfProtocol.h"
#include "CrsfDeviceManager.h"
#include "CrsfCommandManager.h"
#include "CrsfTask.h"

#include "BatteryMonitor.h"
#include "BatterySafety.h"
#include "I2cBus.h"
#include "TouchController.h"
#include "ModelManager.h"
#include "OutputTestSafety.h"
#include "RuntimeSafety.h"
#include "StartupPreflight.h"
#include "AlertCenter.h"
#include "RuntimeSupervisor.h"
#include "DisplayController.h"
#include "FeedbackController.h"
#include "InactivityMonitor.h"
#include "ModelTimer.h"
#include "TouchControlManager.h"
#include "SystemController.h"
#include "FirmwareUpdateManager.h"
#include "TelemetrySessionLogger.h"
#include "FirmwareSelfTest.h"
#include "SecureUpdatePortal.h"

#include "UiManager.h"
#include "UiTheme.h"
#include "MenuManager.h"

// ==========================================================
// SETUP
// ==========================================================

void setup() {
    // Keep the backlight physically dark from the first executable line.
    DisplayController_prepareBoot();
    TouchController_prepareBoot();
    DEBUG_BEGIN(115200);
    delay(300);

    DEBUG_PRINTLN("");
    DEBUG_PRINTLN("================================");
    DEBUG_PRINTF(" %s Firmware v%s\n", SOURCETX_PRODUCT_NAME,
        SOURCETX_FIRMWARE_VERSION);
    DEBUG_PRINTLN(" ESP32-S3 + CRSF + LVGL");
    DEBUG_PRINTLN("================================");
    BootDiagnostics_begin();

    if (!SharedState_begin()) {
        DEBUG_PRINTLN("[CRITICAL] SharedState failed");
        delay(1000);
        ESP.restart();
    }

    InputManager_begin();
    ChannelManager_begin();
    RuntimeSafety_begin();

    if (!FirmwareSelfTest_run()) {
        DEBUG_PRINTLN("[CRITICAL] Firmware self-test failed");
        SharedState_setSystemMode(SYSTEM_MODE_ERROR);
    }

    ModelManager_begin();
    TouchControlManager_begin();
    ModelTimer_begin();
    OutputTestSafety_begin();

    if (!CrsfDeviceManager_begin()) {
        DEBUG_PRINTLN("[CRITICAL] CRSF device manager failed");
    }
    if (!CrsfCommandManager_begin()) {
        DEBUG_PRINTLN("[CRITICAL] CRSF command manager failed");
    }

    I2cBus_begin();
    TouchController_begin();
    BatteryMonitor_begin();
    BatterySafety_begin();
    DisplayController_begin(BatterySafety_settings());
    FeedbackController_begin(BatterySafety_settings());
    InactivityMonitor_begin(BatterySafety_settings());
    StartupPreflight_begin();
    RuntimeSupervisor_begin();
    SystemController_begin();
    AlertCenter_begin();
    FirmwareUpdateManager_begin();
    TelemetrySessionLogger_begin();
    SecureUpdatePortal_begin();

    // Start the protected real-time link before constructing the UI. Only the
    // explicitly requested module-boot grace is now 5 seconds; core, priority,
    // baud rate, GPIO, and 250 Hz frame timing remain unchanged.
    if (!CrsfProtocol_begin()) {
        DEBUG_PRINTLN("[CRITICAL] CRSF UART initialization failed");
        SharedState_setSystemMode(SYSTEM_MODE_ERROR);
    } else if (!CrsfTask_begin()) {
        DEBUG_PRINTLN("[CRITICAL] CRSF task failed");
        SharedState_setSystemMode(SYSTEM_MODE_ERROR);
    }

    const uint32_t bootElapsedMs = millis();
    if (bootElapsedMs < DISPLAY_BOOT_DARK_MS) {
        delay(DISPLAY_BOOT_DARK_MS - bootElapsedMs);
    }

    // Load the saved palette before constructing LVGL. Later changes are
    // applied live by UiLiveTheme without restarting the transmitter.
    UiTheme::configure(
        BatterySafety_settings().themeMode,
        ModelManager_loadUiAccentColor()
    );
    UiManager_begin();
    MenuManager_begin();
    // Render the first black splash frame before enabling the backlight so no
    // uninitialized/pixelated framebuffer is ever visible.
    lv_timer_handler();
    lv_refr_now(nullptr);
    DisplayController_turnOn();

    DEBUG_PRINTF("[SYSTEM] Setup complete in %lums\n", (unsigned long)millis());
}

// ==========================================================
// MAIN UI LOOP
//
// Arduino loop is configured on core 1 by your board settings.
// CRSF task is pinned to core 0.
// ==========================================================

void loop() {
    lv_timer_handler();

    InputManager_updateActionButton();

    MenuManager_update();
    DisplayController_update();
    SystemController_update();
    TelemetrySessionLogger_update();
    FeedbackController_update();
    FirmwareUpdateManager_update();
    SecureUpdatePortal_update();
    UiManager_update();

    delay(UI_LOOP_DELAY_MS);
}
