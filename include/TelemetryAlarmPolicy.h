#ifndef TELEMETRY_ALARM_POLICY_H
#define TELEMETRY_ALARM_POLICY_H

#include <stdint.h>

#include "SourceTxDefaults.h"

namespace TelemetryAlarmPolicy {

constexpr uint8_t DEFAULT_LQ_WARNING_PERCENT =
    SourceTxDefaults::TELEMETRY_LQ_WARNING_PERCENT;
constexpr uint16_t DEFAULT_LOSS_DELAY_MS =
    SourceTxDefaults::TELEMETRY_LOSS_DELAY_MS;

inline uint8_t sanitizeWarningPercent(uint8_t value) {
    return value >= 5 && value <= 80
        ? value
        : DEFAULT_LQ_WARNING_PERCENT;
}

inline uint8_t clearPercent(uint8_t warningPercent) {
    return (uint8_t)(sanitizeWarningPercent(warningPercent) + 10);
}

inline uint16_t sanitizeLossDelayMs(uint16_t value) {
    return value >= 500 && value <= 10000
        ? value
        : DEFAULT_LOSS_DELAY_MS;
}

inline bool linkIsLow(uint8_t linkQuality, uint8_t warningPercent) {
    return linkQuality <= sanitizeWarningPercent(warningPercent);
}

inline bool linkHasCleared(uint8_t linkQuality, uint8_t warningPercent) {
    return linkQuality >= clearPercent(warningPercent);
}

inline bool lossDelayElapsed(
    uint32_t nowMs,
    uint32_t lostSinceMs,
    uint16_t delayMs
) {
    return lostSinceMs != 0 &&
        nowMs - lostSinceMs >= sanitizeLossDelayMs(delayMs);
}

}  // namespace TelemetryAlarmPolicy

#endif
