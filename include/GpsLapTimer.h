#ifndef GPS_LAP_TIMER_H
#define GPS_LAP_TIMER_H

#include <stdint.h>

#include "Types.h"

struct GpsLapTimerSnapshot {
    bool gateSet = false;
    bool gpsReady = false;
    bool timing = false;
    bool waitingForApproach = false;
    uint8_t satellites = 0;
    uint16_t speedDeciKph = 0;
    uint16_t lapCount = 0;
    uint32_t currentLapMs = 0;
    uint32_t lastLapMs = 0;
    uint32_t bestLapMs = 0;
};

void GpsLapTimer_begin();
void GpsLapTimer_update();
GpsLapTimerSnapshot GpsLapTimer_snapshot();

// A gate is accepted only from a fresh GPS fix while the vehicle is moving,
// because course-over-ground is required to determine the crossing direction.
bool GpsLapTimer_canSetGate(const TelemetryState &telemetry);
bool GpsLapTimer_setGate(const TelemetryState &telemetry);
void GpsLapTimer_resetLaps();
bool GpsLapTimer_clearGate();
bool GpsLapTimer_clearAllStoredGates();

// Keep model-owned gate data aligned with the compact model catalog.
void GpsLapTimer_onModelCreated(uint8_t modelIndex);
void GpsLapTimer_onModelCopied(uint8_t sourceIndex, uint8_t destinationIndex);
void GpsLapTimer_onModelDeleted(uint8_t deletedIndex, uint8_t previousCount);
bool GpsLapTimer_applyModelDeletion(
    uint8_t deletedIndex,
    uint8_t previousCount,
    uint32_t transactionId
);
bool GpsLapTimer_onModelReset(uint8_t modelIndex);

#endif
