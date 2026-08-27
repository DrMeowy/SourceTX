#include "RxBatteryCalibration.h"

#include <string.h>

namespace RxBatteryCalibration {

bool sanitize(RxBatteryConfig &config) {
    const RxBatteryConfig before = config;
    if (
        config.voltageScalePermille < MIN_SCALE_PERMILLE ||
        config.voltageScalePermille > MAX_SCALE_PERMILLE
    ) config.voltageScalePermille =
        SourceTxDefaults::RX_BATTERY_SCALE_PERMILLE;
    if (config.cellCount > RX_BATTERY_CELLS_8S) {
        config.cellCount = RX_BATTERY_CELLS_AUTO;
    }
    if (
        config.lowMvPerCell <
            SourceTxDefaults::BATTERY_LOW_MIN_MV_PER_CELL ||
        config.lowMvPerCell >
            SourceTxDefaults::BATTERY_LOW_MAX_MV_PER_CELL
    ) config.lowMvPerCell = SourceTxDefaults::RX_BATTERY_LOW_MV_PER_CELL;
    if (
        config.criticalMvPerCell <
            SourceTxDefaults::BATTERY_CRITICAL_MIN_MV_PER_CELL ||
        config.criticalMvPerCell >
            SourceTxDefaults::BATTERY_CRITICAL_MAX_MV_PER_CELL ||
        config.criticalMvPerCell >= config.lowMvPerCell
    ) config.criticalMvPerCell =
        SourceTxDefaults::RX_BATTERY_CRITICAL_MV_PER_CELL;
    return memcmp(&before, &config, sizeof(config)) != 0;
}

uint16_t scaleForMeasurement(uint32_t reportedMv, uint32_t measuredMv) {
    if (reportedMv < 100 || measuredMv < 100) {
        return SourceTxDefaults::RX_BATTERY_SCALE_PERMILLE;
    }
    const uint32_t rounded =
        (measuredMv * SourceTxDefaults::PERMILLE_BASE + reportedMv / 2ULL) /
        reportedMv;
    if (rounded < MIN_SCALE_PERMILLE) return MIN_SCALE_PERMILLE;
    if (rounded > MAX_SCALE_PERMILLE) return MAX_SCALE_PERMILLE;
    return (uint16_t)rounded;
}

uint32_t correctedMillivolts(
    uint32_t reportedMv,
    const RxBatteryConfig &config
) {
    if (reportedMv == 0) return 0;
    return (uint32_t)(
        (reportedMv * (uint64_t)config.voltageScalePermille +
         SourceTxDefaults::PERMILLE_BASE / 2ULL) /
        SourceTxDefaults::PERMILLE_BASE
    );
}

uint8_t resolvedCellCount(
    uint32_t correctedMv,
    const RxBatteryConfig &config
) {
    if (config.cellCount != RX_BATTERY_CELLS_AUTO) {
        return (uint8_t)config.cellCount;
    }
    (void)correctedMv;
    // Voltage alone cannot safely distinguish overlapping LiPo ranges. For example, a dangerously discharged 2S
    // pack can look like a healthy 1S pack.
    return 0;
}

uint16_t millivoltsPerCell(
    uint32_t correctedMv,
    const RxBatteryConfig &config
) {
    const uint8_t cells = resolvedCellCount(correctedMv, config);
    return cells == 0 ? 0 : (uint16_t)(correctedMv / cells);
}

uint8_t estimatedPercent(
    uint32_t correctedMv,
    const RxBatteryConfig &config
) {
    const uint16_t perCell = millivoltsPerCell(correctedMv, config);
    if (perCell >= SourceTxDefaults::RX_BATTERY_FULL_MV_PER_CELL) return 100;
    if (perCell <= SourceTxDefaults::BATTERY_EMPTY_MV_PER_CELL) return 0;
    return (uint8_t)(
        (perCell - SourceTxDefaults::BATTERY_EMPTY_MV_PER_CELL) * 100UL /
        (SourceTxDefaults::RX_BATTERY_FULL_MV_PER_CELL -
         SourceTxDefaults::BATTERY_EMPTY_MV_PER_CELL)
    );
}

const char *cellCountName(RxBatteryCellCount cellCount) {
    static const char *const names[] = {
        "AUTO", "1S", "2S", "3S", "4S", "5S", "6S", "7S", "8S"
    };
    const uint8_t index = (uint8_t)cellCount;
    return index <= RX_BATTERY_CELLS_8S ? names[index] : names[0];
}

}  // namespace RxBatteryCalibration
