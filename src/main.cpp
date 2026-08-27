#include <Arduino.h>
#include <lvgl.h>

#include "Config.h"
#include "Debug.h"
#include "FirmwareInfo.h"
#include "BootDiagnostics.h"
#include "CrashReport.h"
#include "DeveloperMode.h"
#include "HardwareProvisioningManager.h"

#include "SharedState.h"
#include "InputManager.h"
#include "InputDiscoveryWizard.h"
#include "ChannelManager.h"
#include "CrsfProtocol.h"
#include "CrsfDeviceManager.h"
#include "ReceiverIdentityManager.h"
#include "ReceiverProfileBindingStore.h"
#include "ReceiverMatchController.h"
#include "CrsfCommandManager.h"
#include "CrsfTask.h"

#include "BatteryMonitor.h"
#include "BatterySafety.h"
#include "I2cBus.h"
#include "TouchController.h"
#include "DisplayOrientation.h"
#include "ModelManager.h"
#include "OutputTestSafety.h"
#include "RuntimeSafety.h"
#include "RuntimeControlManager.h"
#include "StartupPreflight.h"
#include "AlertCenter.h"
#include "RuntimeSupervisor.h"
#include "Backlight.h"
#include "FeedbackController.h"
#include "StatusIndicatorController.h"
#include "InactivityMonitor.h"
#include "ModelTimer.h"
#include "TouchControlManager.h"
#include "FirmwareUpdateManager.h"
#include "TelemetrySessionLogger.h"
#include "TelemetryRunHistory.h"
#include "GpsLapTimer.h"
#include "FirmwareSelfTest.h"
#include "SourceTxUpdater.h"

#include "UiManager.h"
#include "UiTheme.h"
#include "MenuManager.h"
#include "DebugPerformanceMonitor.h"
#include "BurnInManager.h"
#include "UiBootSplashRenderer.h"

SET_LOOP_TASK_STACK_SIZE(UI_TASK_STACK_BYTES);

namespace {

constexpr uint32_t SERIAL_BOOT_SETTLE_MS = 80;
constexpr uint32_t CRITICAL_RESTART_DELAY_MS = 1000;

bool bootSplashVisible = false;

void serviceBootSplash() {
    if (!bootSplashVisible) return;
    if (UiBootSplashRenderer_isRunning()) return;
    lv_timer_handler();
    lv_refr_now(nullptr);
}

bool publishInitialChannels() {
    RadioControlSettings inputMap;
    ModelConfig model;
    uint8_t modelIndex = 1;
    if (!SharedState_getRadioControlSettings(inputMap, 0) ||
        !SharedState_getActiveModel(model, modelIndex, 0)) {
        return false;
    }

    InputSnapshot inputs;
    InputManager_readRadioInputs(inputMap, inputs);

    int initialInputs[RADIO_INPUT_SLOT_COUNT];
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        initialInputs[slot] = inputs.radioRaw[slot];
    }

    uint16_t channels[CRSF_CHANNEL_COUNT];
    ChannelManager_buildChannels(initialInputs, inputMap, model, channels);
    return SharedState_setRcChannels(
        channels,
        inputs.radioRaw,
        initialInputs,
        0
    );
}

}  // namespace

void setup() {
    // USB remains the fixed recovery path; other GPIOs come from the saved profile.
    HardwareProvisioningManager_begin();
    DisplayOrientation_begin();
    Backlight_prepareBoot();
    TouchController_prepareBoot();
    DEBUG_BEGIN(115200);
    // Panic capture writes only to RTC memory.
    CrashReport_installPanicHandler();
    // Briefly wait for USB so early boot faults remain readable.
    delay(SERIAL_BOOT_SETTLE_MS);

    DEBUG_PRINTLN("");
    DEBUG_PRINTLN("================================");
    DEBUG_PRINTF(" %s Firmware v%s\n", SOURCETX_PRODUCT_NAME,
        SOURCETX_FIRMWARE_VERSION);
    DEBUG_PRINTLN(" ESP32-S3 + CRSF + LVGL");
    DEBUG_PRINTLN("================================");
    BootDiagnostics_begin();

    if (!SharedState_begin()) {
        DEBUG_PRINTLN("[CRITICAL] SharedState failed");
        delay(CRITICAL_RESTART_DELAY_MS);
        ESP.restart();
    }

    InputManager_begin();
    ChannelManager_begin();
    RuntimeSafety_begin();
    // Settings-domain caching depends on developer visibility.
    DeveloperMode_begin();

    if (!FirmwareSelfTest_run()) {
        DEBUG_PRINTLN("[CRITICAL] Firmware self-test failed");
        SharedState_setSystemMode(SYSTEM_MODE_ERROR);
    }

    ModelManager_begin();
    RuntimeControlManager_begin();
    publishInitialChannels();

    TransmitterSettings bootSettings =
        ModelManager_createDefaultTransmitterSettings();
    ModelManager_loadTransmitterSettings(bootSettings);
    Backlight_begin(bootSettings);
    UiTheme::configure(
        bootSettings.themeMode,
        ModelManager_loadUiAccentColor()
    );
    UiManager_beginBootstrap();

    const uint32_t bootElapsedMs = millis();
    if (bootElapsedMs < DISPLAY_BOOT_DARK_MS) {
        delay(DISPLAY_BOOT_DARK_MS - bootElapsedMs);
    }
    if (bootSettings.bootSplashEnabled) {
        UiManager_showBootSplash();
        lv_timer_handler();
        lv_refr_now(nullptr);
        Backlight_turnOn();
        MenuManager_noteBootSplashVisible();
        bootSplashVisible = true;
        UiBootSplashRenderer_begin();
    }

    TouchControlManager_begin();
    ModelTimer_begin();
    OutputTestSafety_begin();
    serviceBootSplash();

    if (!CrsfDeviceManager_begin()) {
        DEBUG_PRINTLN("[CRITICAL] CRSF device manager failed");
    }
    if (!ReceiverIdentityManager_begin()) {
        DEBUG_PRINTLN("[CRITICAL] Receiver identity manager failed");
    }
    if (!ReceiverProfileBindingStore_begin()) {
        DEBUG_PRINTLN("[RXMATCH] Binding storage started in safe empty mode");
    }
    if (!ReceiverMatchController_begin()) {
        DEBUG_PRINTLN("[RXMATCH] Receiver matching remains safely inhibited");
    }
    if (!CrsfCommandManager_begin()) {
        DEBUG_PRINTLN("[CRITICAL] CRSF command manager failed");
    }

    I2cBus_begin();
    TouchController_begin();
    serviceBootSplash();
    BatteryMonitor_begin();
    BatterySafety_begin();
    FeedbackController_begin(BatterySafety_settings());
    StatusIndicatorController_begin();
    InactivityMonitor_begin(BatterySafety_settings());
    StartupPreflight_begin();
    RuntimeSupervisor_begin();
    AlertCenter_begin();
    FirmwareUpdateManager_begin();
    TelemetrySessionLogger_begin();
    TelemetryRunHistory_begin();
    GpsLapTimer_begin();
    SourceTxUpdater_begin();
    BurnInManager_prepareSafety();
    serviceBootSplash();

    // Start the 250 Hz channel task before constructing the full UI.
    if (!CrsfProtocol_begin()) {
        DEBUG_PRINTLN("[CRITICAL] CRSF UART initialization failed");
        SharedState_setSystemMode(SYSTEM_MODE_ERROR);
    } else if (!CrsfTask_begin()) {
        DEBUG_PRINTLN("[CRITICAL] CRSF task failed");
        SharedState_setSystemMode(SYSTEM_MODE_ERROR);
    }
    serviceBootSplash();

    // UiManager services LVGL between construction groups to keep the splash moving.
    UiBootSplashRenderer_finishAndStop();
    UiManager_finishBegin();
    bootSplashVisible = false;
    CrashReport_begin();
    DebugPerformanceMonitor_begin();
    MenuManager_begin();
    BurnInManager_begin();

    lv_timer_handler();
    lv_refr_now(nullptr);
    if (!Backlight_isOn()) Backlight_turnOn();

    DEBUG_PRINTF("[SYSTEM] Setup complete in %lums\n", (unsigned long)millis());
}

// Arduino loop is configured on core 1 by your board settings. CRSF task is pinned to core 0.

void loop() {
    DebugPerformanceMonitor_noteLoop();
    lv_timer_handler();

    MenuManager_update();
    InputDiscoveryWizard_update();
    CrashReport_update(MenuManager_currentScreen());
    RuntimeControlManager_update();
    Backlight_update();
    TelemetrySessionLogger_update();
    GpsLapTimer_update();
    FeedbackController_update();
    StatusIndicatorController_update();
    FirmwareUpdateManager_update();
    SourceTxUpdater_update();
    UiManager_update();
    DebugPerformanceMonitor_update();
    BurnInManager_update();

    delay(UI_LOOP_DELAY_MS);
}
