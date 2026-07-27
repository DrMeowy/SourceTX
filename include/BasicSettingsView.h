#ifndef BASIC_SETTINGS_VIEW_H
#define BASIC_SETTINGS_VIEW_H

#include "BasicSettingsEditor.h"
#include "Types.h"

void BasicSettingsView_showChannelPick(
    BasicEditKind kind,
    const ModelConfig &model,
    int editingChannel
);
void BasicSettingsView_showReverse(const ChannelConfig &channel, int channelIndex);
void BasicSettingsView_showEndpoints(
    const ChannelConfig &channel,
    int channelIndex,
    int selectedField,
    bool channelFocused
);
void BasicSettingsView_showTrim(
    const ChannelConfig &channel,
    int channelIndex,
    bool channelFocused
);
void BasicSettingsView_showDrExpo(
    const ModelConfig &model,
    int channelIndex,
    bool editingRate
);
void BasicSettingsView_showChannelMap(const ChannelConfig &channel, int channelIndex);
void BasicSettingsView_showDeadZone(
    const RadioControlSettings &settings,
    int selectedField
);
void BasicSettingsView_showCalibration(
    CalibrationStep step,
    const StickCalibration &working,
    const bool captured[6],
    bool validationError,
    int liveValue
);

#endif
