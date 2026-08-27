#include "TelemetryRunMetrics.h"

namespace {

constexpr uint16_t STATIONARY_SPEED_DECI_KPH = 10;  // 1.0 km/h
constexpr uint16_t LAUNCH_SPEED_DECI_KPH = 20;      // 2.0 km/h
constexpr uint16_t FIFTY_KPH_DECI = 500;
constexpr uint16_t ONE_HUNDRED_KPH_DECI = 1000;
constexpr uint32_t MAX_INTEGRATION_GAP_MS = 2000;
constexpr uint32_t MAX_ACCELERATION_RUN_MS = 60000;

}  // namespace

void TelemetryRunMetrics_reset(TelemetryRunMetricsState &state) {
    state = TelemetryRunMetricsState{};
}

void TelemetryRunMetrics_update(
    TelemetryRunMetricsState &state,
    uint32_t gpsTimestampMs,
    uint16_t speedDeciKph
) {
    if (gpsTimestampMs == 0) return;
    if (
        state.gpsInitialized &&
        gpsTimestampMs == state.previousGpsTimestampMs
    ) return;

    if (!state.gpsInitialized) {
        state.gpsInitialized = true;
        state.previousGpsTimestampMs = gpsTimestampMs;
        state.previousSpeedDeciKph = speedDeciKph;
        state.maximumSpeedDeciKph = speedDeciKph;
        if (speedDeciKph <= STATIONARY_SPEED_DECI_KPH) {
            state.launchArmed = true;
            state.launchBaselineMs = gpsTimestampMs;
        }
        return;
    }

    const uint32_t elapsedMs = gpsTimestampMs - state.previousGpsTimestampMs;
    if (elapsedMs > 0 && elapsedMs <= MAX_INTEGRATION_GAP_MS) {
        // A deci-km/h equals 1/36 mm/ms. Trapezoidal integration therefore
        // divides the sum of the two endpoint speeds by 72.
        state.distanceMm +=
            ((uint64_t)(state.previousSpeedDeciKph + speedDeciKph) *
                elapsedMs + 36U) /
            72U;
    }

    if (speedDeciKph > state.maximumSpeedDeciKph) {
        state.maximumSpeedDeciKph = speedDeciKph;
    }

    if (speedDeciKph <= STATIONARY_SPEED_DECI_KPH) {
        state.launchArmed = true;
        state.launchActive = false;
        state.launchBaselineMs = gpsTimestampMs;
    } else if (
        state.launchArmed && !state.launchActive &&
        speedDeciKph >= LAUNCH_SPEED_DECI_KPH
    ) {
        state.launchActive = true;
        state.launchArmed = false;
        state.launchStartedMs = state.launchBaselineMs != 0
            ? state.launchBaselineMs
            : state.previousGpsTimestampMs;
    }

    if (state.launchActive && state.launchStartedMs != 0) {
        const uint32_t runMs = gpsTimestampMs - state.launchStartedMs;
        if (runMs > MAX_ACCELERATION_RUN_MS) {
            state.launchActive = false;
        } else {
            if (speedDeciKph >= FIFTY_KPH_DECI &&
                state.previousSpeedDeciKph < FIFTY_KPH_DECI) {
                state.zeroTo50Ms = runMs;
            }
            if (
                speedDeciKph >= ONE_HUNDRED_KPH_DECI &&
                state.previousSpeedDeciKph < ONE_HUNDRED_KPH_DECI
            ) {
                state.zeroTo100Ms = runMs;
                state.launchActive = false;
            }
        }
    }

    state.previousGpsTimestampMs = gpsTimestampMs;
    state.previousSpeedDeciKph = speedDeciKph;
}
