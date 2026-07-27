#ifndef SURFACE_SETUP_VIEW_H
#define SURFACE_SETUP_VIEW_H

#include "Types.h"

const char *SurfaceSetupView_profileName(uint8_t profile);
void SurfaceSetupView_showProfiles(const ModelConfig &model, int selected);
void SurfaceSetupView_showProfileEdit(
    const ModelConfig &model,
    uint8_t profile,
    int selected
);
void SurfaceSetupView_showFourWheelSteer(
    const ModelConfig &model,
    int selected
);

#endif
