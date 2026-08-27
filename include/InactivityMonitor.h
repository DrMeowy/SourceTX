#ifndef INACTIVITY_MONITOR_H
#define INACTIVITY_MONITOR_H

#include "Types.h"

void InactivityMonitor_begin(const TransmitterSettings &settings);
void InactivityMonitor_configure(const TransmitterSettings &settings);
void InactivityMonitor_noteActivity();
void InactivityMonitor_update();
bool InactivityMonitor_warningActive();

#endif
