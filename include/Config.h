#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// ==========================================================
// GLOBAL BUILD CONFIG
// ==========================================================
#define DEBUG_ENABLED 1

// The current 4 MB transmitter build is intentionally USB-only. The complete
// signed Wi-Fi updater remains in the source tree and is enabled by the
// esp32s3_supermini_ota PlatformIO environment for future hardware/testing.
#ifndef SOURCETX_WIFI_UPDATE
#define SOURCETX_WIFI_UPDATE 0
#endif

// ==========================================================
// BOARD
// ESP32-S3 SuperMini
// ==========================================================
// ==========================================================
// CORE ASSIGNMENT
// ==========================================================
#define CRSF_TASK_CORE 0

// Arduino loop normally runs on core 1 on ESP32 Arduino.
// We will keep LVGL/UI in the normal loop.

// ==========================================================
// CRSF CONFIG
// ==========================================================
#define CRSF_BAUDRATE       400000
#define CRSF_PIN            42
#define CRSF_TASK_STACK     4096
#define CRSF_TASK_PRIORITY  3
#define CRSF_SEND_RATE_HZ   250
#define CRSF_SEND_PERIOD_MS 4
#define CRSF_MODULE_BOOT_DELAY_MS 5000

// CRSF channel values
#define CRSF_CHANNEL_MIN    172
#define CRSF_CHANNEL_MID    992
#define CRSF_CHANNEL_MAX    1811
#define CRSF_CHANNEL_COUNT  16

// ==========================================================
// ANALOG INPUT PINS
// ==========================================================
#define PIN_STEERING 6
#define PIN_THROTTLE 5

// ==========================================================
// BUTTON / NAVIGATION PINS
// Active LOW using INPUT_PULLUP
// ==========================================================
#define BUTTON_PIN    4

#define NAV_UP        35
#define NAV_DOWN      36
#define NAV_LEFT      37
#define NAV_RIGHT     38
#define NAV_MID       39

// ==========================================================
// DISPLAY / BACKLIGHT
// ==========================================================
#define TFT_LED       3
#define DISPLAY_BOOT_DARK_MS       1500
#define DISPLAY_SPLASH_DURATION_MS 1800
#define DISPLAY_PWM_FREQUENCY_HZ  12000
#define DISPLAY_PWM_RESOLUTION_BITS 8

// Optional production feedback hardware. Leave -1 until a revision assigns
// the pins; the controller and event policy remain fully operational as a
// no-hardware backend in development builds.
#define FEEDBACK_BUZZER_PIN         -1
#define FEEDBACK_VIBRATION_PIN      34
#define FEEDBACK_VIBRATION_ACTIVE_HIGH 1

// ==========================================================
// I2C
// ==========================================================
#define I2C_SDA       8
#define I2C_SCL       9
#define I2C_FREQUENCY_HZ 100000

// FocalTech FT6x36-family capacitive touch controller. The controller shares
// the I2C bus with INA219; only reset and interrupt require dedicated pins.
#define TOUCH_INT_PIN       12
#define TOUCH_RST_PIN       11
#define TOUCH_I2C_ADDRESS   0x38
#define TOUCH_FALLBACK_POLL_MS 25

// ==========================================================
// TIMING
// ==========================================================
#define UI_LOOP_DELAY_MS        5
#define UI_REFRESH_PERIOD_MS    50
#define BATTERY_REFRESH_MS      500
#define BATTERY_ALARM_CONFIRM_MS 1500
#define BATTERY_ALARM_HYSTERESIS_MV 100
#define TELEMETRY_TIMEOUT_MS    1000

// Output-test safety foundation. Channel injection remains compile-time
// disabled until the test flow has been validated on hardware.
#define OUTPUT_TEST_OVERRIDE_ENABLED      0
#define OUTPUT_TEST_NEUTRAL_PERCENT        5
#define OUTPUT_TEST_ARM_HOLD_MS         1500
#define OUTPUT_TEST_INACTIVITY_TIMEOUT_MS 10000

// Startup and action-button safety behavior.
#define PREFLIGHT_THROTTLE_SAFE_PERCENT 5
#define PREFLIGHT_STABLE_TIME_MS        500
#define ACTION_BUTTON_LONG_PRESS_MS     2000

// Runtime safety supervisor. This module observes existing shared-state
// counters from core 1; it does not alter CRSF transport or task timing.
#define SAFETY_SUPERVISOR_BOOT_GRACE_MS        7000
#define SAFETY_CHANNEL_STALE_MS                 100
#define SAFETY_CHANNEL_FAULT_CONFIRM_MS         500
#define SAFETY_CHANNEL_RECOVERY_MS             1000
#define SAFETY_TIMING_MISSES_PER_SECOND           25
#define SAFETY_TIMING_WARNING_HOLD_MS           5000
#define SAFETY_LOW_HEAP_BYTES                  49152
#define SAFETY_LOW_HEAP_CLEAR_BYTES            65536
#define SAFETY_LOW_LVGL_BYTES                  16384
#define SAFETY_LOW_LVGL_CLEAR_BYTES            32768
#define SAFETY_HIGH_LVGL_FRAGMENT_PERCENT         70
#define SAFETY_LVGL_FRAGMENT_CLEAR_PERCENT        40
#define SAFETY_LOW_HEAP_CONFIRM_MS              3000

// ==========================================================
// INPUT PROCESSING
// ==========================================================
#define ADC_RESOLUTION_BITS 12
#define ADC_MAX_VALUE       4095

// Center dead zone is now adjustable per model in Basic Settings.
// Defaults are stored in ModelConfig; no fixed raw-ADC deadband is used.

// EMA smooths ADC noise; lower values are steadier but add settling time.
// 0.20 is a simulated baseline and should be hardware-tuned if necessary.
#define STICK_EMA_ALPHA     0.20f

// Minimum smoothed ADC change reported outside the model's center dead zone.
#define STICK_OUTPUT_HYSTERESIS  5

// ==========================================================
// MENU CONFIG
// ==========================================================
#define MODEL_COUNT_MAX 20

#endif
