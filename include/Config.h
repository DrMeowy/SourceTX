#ifndef CONFIG_H
#define CONFIG_H

// Arduino is optional for native tests.
#ifdef ARDUINO
#include <Arduino.h>
#endif

#define DEBUG_ENABLED 1

// Enabled by OTA build profiles.
#ifndef SOURCETX_WIFI_UPDATE
#define SOURCETX_WIFI_UPDATE 0
#endif

// The 4 MB target boots a small updater from the factory partition. The
// transmitter application only contains the launcher.
#ifndef SOURCETX_RECOVERY_LAUNCHER
#define SOURCETX_RECOVERY_LAUNCHER 0
#endif

#ifndef SOURCETX_RECOVERY_UPDATER
#define SOURCETX_RECOVERY_UPDATER 0
#endif

// Enabled by the hardware soak profile.
#ifndef SOURCETX_BURN_IN_TEST
#define SOURCETX_BURN_IN_TEST 0
#endif

#define CRSF_TASK_CORE 0

// CRSF
#define CRSF_BAUDRATE       400000
#define CRSF_PIN            42
#define CRSF_TASK_STACK     5120
#define CRSF_TASK_PRIORITY  3
#define CRSF_SEND_RATE_HZ   250U
#define CRSF_SEND_PERIOD_MS (1000U / CRSF_SEND_RATE_HZ)
static_assert(
    1000U % CRSF_SEND_RATE_HZ == 0,
    "CRSF send rate must divide evenly into one second"
);
// Module discovery probe interval.
#define CRSF_MODULE_PROBE_INTERVAL_MS 250U

#define CRSF_CHANNEL_MIN    172
#define CRSF_CHANNEL_MID    992
#define CRSF_CHANNEL_MAX    1811
#define CRSF_CHANNEL_COUNT  16

// Default control pins
#define PIN_STEERING 6
#define PIN_THROTTLE 5

// Navigation, active LOW
#define NAV_UP        35
#define NAV_DOWN      36
#define NAV_LEFT      37
#define NAV_RIGHT     38
#define NAV_MID       39

// Display / backlight
#define TFT_LED       3
// Backlight stays off until the first complete frame.
#define DISPLAY_BOOT_DARK_MS       800
#define DISPLAY_SPLASH_DURATION_MS 1800
#define DISPLAY_PWM_FREQUENCY_HZ  12000
#define DISPLAY_PWM_RESOLUTION_BITS 8

// I2C
#define I2C_SDA       8
#define I2C_SCL       9
#define I2C_FREQUENCY_HZ 100000

// FT6x36 touch controller; shares I2C with INA219.
#define TOUCH_INT_PIN       12
#define TOUCH_RST_PIN       11
#define TOUCH_I2C_ADDRESS   0x38
#define TOUCH_FALLBACK_POLL_MS 25

// Timing
#define UI_LOOP_DELAY_MS        5
#define UI_TASK_STACK_BYTES     (16U * 1024U)
#define UI_REFRESH_PERIOD_MS    50
#define BATTERY_REFRESH_MS      500
#define BATTERY_ALARM_CONFIRM_MS 1500
#define BATTERY_ALARM_HYSTERESIS_MV 100
#define TELEMETRY_TIMEOUT_MS    1000
// ELRS management polling
#define CRSF_MODULE_STATUS_POLL_MS 500U
#define CRSF_MODULE_STATUS_TIMEOUT_MS 1500U
// Confirm disconnect and arm changes across two polls.
#define CRSF_MODULE_STATUS_DISCONNECT_CONFIRM_MS 1000U
#define CRSF_MODULE_STATUS_ARM_CONFIRM_MS 1000U
// Telemetry freshness
#define RECEIVER_BATTERY_TIMEOUT_MS 10000
#define GPS_TELEMETRY_TIMEOUT_MS 5000
#define OPTIONAL_TELEMETRY_TIMEOUT_MS 10000

// Output test remains compile-time disabled.
#define OUTPUT_TEST_OVERRIDE_ENABLED      0
#define OUTPUT_TEST_NEUTRAL_PERCENT        5
#define OUTPUT_TEST_ARM_HOLD_MS         1500
#define OUTPUT_TEST_INACTIVITY_TIMEOUT_MS 10000

// Startup throttle interlock
#define PREFLIGHT_THROTTLE_SAFE_PERCENT 3
#define PREFLIGHT_STABLE_TIME_MS        500

// Runtime supervisor thresholds
#define SAFETY_SUPERVISOR_BOOT_GRACE_MS        7000
#define SAFETY_CHANNEL_STALE_MS                 100
#define SAFETY_CHANNEL_FAULT_CONFIRM_MS         500
#define SAFETY_CHANNEL_RECOVERY_MS             1000
#define SAFETY_TIMING_MISSES_PER_SECOND           25
#define SAFETY_TIMING_WARNING_HOLD_MS           5000
#define SAFETY_LOW_HEAP_BYTES                  49152
#define SAFETY_LOW_HEAP_CLEAR_BYTES            65536
#define SAFETY_LOW_LVGL_BYTES                  49152
#define SAFETY_LOW_LVGL_CLEAR_BYTES            81920
#define SAFETY_LOW_LVGL_BIGGEST_BYTES          24576
#define SAFETY_LOW_LVGL_BIGGEST_CLEAR_BYTES    49152
#define SAFETY_HIGH_LVGL_FRAGMENT_PERCENT         70
#define SAFETY_LVGL_FRAGMENT_CLEAR_PERCENT        40
#define SAFETY_LOW_HEAP_CONFIRM_MS              3000

// Input processing
#define ADC_RESOLUTION_BITS 12
#define ADC_MAX_VALUE       ((1U << ADC_RESOLUTION_BITS) - 1U)
#define ADC_CENTER_VALUE    ((ADC_MAX_VALUE + 1U) / 2U)

// Trim one high and one low ADC sample per frame.
#define ADC_TRIMMED_SAMPLE_COUNT 5

// Motion-adaptive low-pass filter
#define STICK_FILTER_MIN_CUTOFF_HZ        3.0f
#define STICK_FILTER_DERIVATIVE_CUTOFF_HZ 10.0f
#define STICK_FILTER_SPEED_BETA           0.010f
#define STICK_FILTER_FAST_DELTA_RAW       32
#define STICK_FILTER_FAST_CUTOFF_HZ       400.0f

// Post-filter output hysteresis
#define STICK_OUTPUT_HYSTERESIS  3

// Digital input debounce
#define RADIO_DIGITAL_DEBOUNCE_MS 12

#define MODEL_COUNT_MAX 20

#endif
