#ifndef TRANSMITTER_MENU_IDS_H
#define TRANSMITTER_MENU_IDS_H

#include "Config.h"

// One shared index map prevents transmitter-menu routes from silently
// drifting whenever an obsolete row is removed or a debug-only row is added.
static constexpr int TX_MENU_TIMER = 0;
static constexpr int TX_MENU_SYSTEM = 1;
static constexpr int TX_MENU_THEME = 2;
static constexpr int TX_MENU_BATTERY = 3;
static constexpr int TX_MENU_TELEMETRY_SETTINGS = 4;
static constexpr int TX_MENU_MODEL_TRANSFER = 5;

static constexpr int TX_MENU_ABOUT = 6;
// This row is appended only after the hidden About-page gesture enables it,
// so every ordinary transmitter-menu index remains stable.
static constexpr int TX_MENU_DEVELOPER = 7;
static constexpr int TX_MENU_EXPERIMENTAL = 8;
static constexpr int TX_MENU_COUNT_NORMAL = 7;
static constexpr int TX_MENU_COUNT_DEVELOPER = 8;

#endif
