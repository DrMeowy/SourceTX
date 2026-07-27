#ifndef TRANSMITTER_SETTINGS_VIEW_H
#define TRANSMITTER_SETTINGS_VIEW_H

#include "Types.h"

enum TransmitterValueKind : uint8_t {
    TX_VALUE_NONE = 0,
    TX_VALUE_BATTERY_TYPE,
    TX_VALUE_WARNINGS_ENABLED,
    TX_VALUE_LOW_THRESHOLD,
    TX_VALUE_CRITICAL_THRESHOLD,
    TX_VALUE_DISPLAY_BRIGHTNESS,
    TX_VALUE_DISPLAY_TIMEOUT
};

void TransmitterSettingsView_showBattery(
    const TransmitterSettings &settings,
    int selected
);
void TransmitterSettingsView_showValue(
    const TransmitterSettings &settings,
    TransmitterValueKind kind
);
void TransmitterSettingsView_showDisplay(
    const TransmitterSettings &settings,
    int selected
);
void TransmitterSettingsView_showDiagnostics();
void TransmitterSettingsView_showAlertHistory(int selected);
void TransmitterSettingsView_showAbout();

#endif
