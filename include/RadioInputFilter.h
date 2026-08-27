#ifndef RADIO_INPUT_FILTER_H
#define RADIO_INPUT_FILTER_H

#include <stdint.h>

#include "Types.h"

// Low-latency adaptive conditioning for physical radio inputs. Digital/touch controls bypass the filter;
// analog control state resets automatically when a slot's GPIO or assigned function changes.
void RadioInputFilter_reset();

int RadioInputFilter_update(
    uint8_t slot,
    int sample,
    const RadioInputSlotSettings &settings
);

#endif
