#include "ModelInputReferences.h"

#include "RadioInputMap.h"

bool ModelInputReferences_routesSlot(
    const ModelConfig &model,
    uint8_t inputSlot
) {
    if (inputSlot >= RADIO_INPUT_SLOT_COUNT) return false;
    const ChannelSource source = RadioInputMap_slotToSource(inputSlot);
    for (const ChannelConfig &channel : model.channels) {
        if (channel.source == source) return true;
    }
    return false;
}
