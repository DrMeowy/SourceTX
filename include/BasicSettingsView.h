#ifndef BASIC_SETTINGS_VIEW_H
#define BASIC_SETTINGS_VIEW_H

#include "BasicSettingsEditor.h"
#include "Types.h"

static constexpr int UI_DEAD_ZONE_STEERING_BASE = 23200;
static constexpr int UI_DEAD_ZONE_THROTTLE_BASE = 23300;

void BasicSettingsView_showChannelPick(
    BasicEditKind kind,
    const ModelConfig &model,
    const RadioControlSettings &inputs,
    int editingChannel
);
void BasicSettingsView_showEndpoints(
    const ChannelConfig &channel,
    int channelIndex,
    int selectedField,
    bool channelFocused
);
void BasicSettingsView_showTrim(
    const ModelConfig &model,
    int channelIndex,
    bool channelFocused,
    bool digitalTrim,
    int selectedField
);
void BasicSettingsView_refreshChannelLive(int channelIndex);
void BasicSettingsView_showDrExpo(
    const ModelConfig &model,
    int channelIndex,
    bool editingRate,
    bool positiveSide
);
void BasicSettingsView_showDeadZone(
    const RadioControlSettings &settings,
    int selectedField
);

#endif
