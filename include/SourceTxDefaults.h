#ifndef SOURCE_TX_DEFAULTS_H
#define SOURCE_TX_DEFAULTS_H

#include <stdint.h>

namespace SourceTxDefaults {

constexpr uint8_t CONTROL_DEAD_ZONE_PERCENT = 2;
constexpr uint16_t MODEL_TIMER_DURATION_SECONDS = 300;
constexpr uint16_t MODEL_TIMER_2_DURATION_SECONDS = 600;

constexpr uint16_t BATTERY_LOW_MIN_MV_PER_CELL = 3300;
constexpr uint16_t BATTERY_LOW_MAX_MV_PER_CELL = 4000;
constexpr uint16_t BATTERY_CRITICAL_MIN_MV_PER_CELL = 3000;
constexpr uint16_t BATTERY_CRITICAL_MAX_MV_PER_CELL = 3800;
constexpr uint16_t BATTERY_THRESHOLD_STEP_MV = 50;
constexpr uint16_t BATTERY_EMPTY_MV_PER_CELL = 3300;
constexpr uint16_t TX_BATTERY_FULL_MV_PER_CELL = 4150;
constexpr uint16_t RX_BATTERY_FULL_MV_PER_CELL = 4200;

constexpr uint16_t TX_BATTERY_LOW_MV_PER_CELL = 3550;
constexpr uint16_t TX_BATTERY_CRITICAL_MV_PER_CELL = 3400;
constexpr uint16_t RX_BATTERY_LOW_MV_PER_CELL = 3500;
constexpr uint16_t RX_BATTERY_CRITICAL_MV_PER_CELL = 3300;
constexpr uint16_t PERMILLE_BASE = 1000;
constexpr uint16_t RX_BATTERY_SCALE_PERMILLE = PERMILLE_BASE;

constexpr uint8_t DISPLAY_BRIGHTNESS_PERCENT = 80;
constexpr uint8_t DISPLAY_TIMEOUT_MINUTES = 5;
constexpr uint8_t INACTIVITY_ALARM_MINUTES = 10;
constexpr uint8_t FEEDBACK_LEVEL_PERCENT = 70;
constexpr uint8_t BOOT_SPLASH_SECONDS = 2;

constexpr uint8_t TELEMETRY_LQ_WARNING_PERCENT = 20;
// Link statistics time out after roughly one second. A shorter confirmation delay keeps the loss warning
// responsive without reacting to one missed telemetry frame.
constexpr uint16_t TELEMETRY_LOSS_DELAY_MS = 500;

}  // namespace SourceTxDefaults

#endif
