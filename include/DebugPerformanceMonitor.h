#ifndef DEBUG_PERFORMANCE_MONITOR_H
#define DEBUG_PERFORMANCE_MONITOR_H

#include "Config.h"

#if DEBUG_ENABLED

// Development-only, touch-through overlay. Sampling stays on the UI core and
// only reads FreeRTOS/heap counters; it never changes the CRSF task or timing.
void DebugPerformanceMonitor_begin();
void DebugPerformanceMonitor_noteLoop();
void DebugPerformanceMonitor_update();
void DebugPerformanceMonitor_setEnabled(bool enabled);
void DebugPerformanceMonitor_toggle();
bool DebugPerformanceMonitor_isEnabled();

#else

inline void DebugPerformanceMonitor_begin() {}
inline void DebugPerformanceMonitor_noteLoop() {}
inline void DebugPerformanceMonitor_update() {}
inline void DebugPerformanceMonitor_setEnabled(bool) {}
inline void DebugPerformanceMonitor_toggle() {}
inline bool DebugPerformanceMonitor_isEnabled() { return false; }

#endif

#endif
