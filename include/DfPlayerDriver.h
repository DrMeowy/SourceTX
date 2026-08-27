#ifndef DFPLAYER_DRIVER_H
#define DFPLAYER_DRIVER_H

#include <Arduino.h>

struct DfPlayerDriverSnapshot {
    bool configured = false;
    bool ready = false;
    bool playing = false;
    uint16_t lastTrack = 0;
    uint16_t errorCount = 0;
};

void DfPlayerDriver_configure(int8_t txPin, int8_t rxPin, uint8_t volumePercent);
void DfPlayerDriver_setVolume(uint8_t volumePercent);
bool DfPlayerDriver_playTrack(uint16_t track);
void DfPlayerDriver_stop();
void DfPlayerDriver_update();
DfPlayerDriverSnapshot DfPlayerDriver_snapshot();

#endif
