#ifndef RX_BATTERY_CALIBRATION_H
#define RX_BATTERY_CALIBRATION_H

#include <stdint.h>

#include "Types.h"

namespace RxBatteryCalibration {

constexpr uint16_t MIN_SCALE_PERMILLE = 250;
constexpr uint16_t MAX_SCALE_PERMILLE = 2000;

bool sanitize(RxBatteryConfig &config);
uint16_t scaleForMeasurement(uint32_t reportedMv, uint32_t measuredMv);
uint32_t correctedMillivolts(uint32_t reportedMv, const RxBatteryConfig &config);
uint8_t resolvedCellCount(uint32_t correctedMv, const RxBatteryConfig &config);
uint16_t millivoltsPerCell(uint32_t correctedMv, const RxBatteryConfig &config);
uint8_t estimatedPercent(uint32_t correctedMv, const RxBatteryConfig &config);
const char *cellCountName(RxBatteryCellCount cellCount);

}  // namespace RxBatteryCalibration

#endif
