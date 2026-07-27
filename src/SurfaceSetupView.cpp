#include "SurfaceSetupView.h"

#include <stdio.h>

#include "UiManager.h"

namespace {

const char *fourWsModeName(FourWheelSteerMode mode) {
    switch (mode) {
        case FOUR_WS_CRAB: return "CRAB";
        case FOUR_WS_FRONT_ONLY: return "FRONT ONLY";
        case FOUR_WS_REAR_ONLY: return "REAR ONLY";
        case FOUR_WS_COUNTER_PHASE:
        default: return "COUNTER PHASE";
    }
}

}  // namespace

const char *SurfaceSetupView_profileName(uint8_t profile) {
    static const char *NAMES[DRIVE_PROFILE_COUNT] = {
        "TRACK", "RAIN", "CRAWL"
    };
    return profile < DRIVE_PROFILE_COUNT ? NAMES[profile] : "TRACK";
}

void SurfaceSetupView_showProfiles(const ModelConfig &model, int selected) {
    static char labels[DRIVE_PROFILE_COUNT + 1][42];
    static const char *items[DRIVE_PROFILE_COUNT + 1];
    const uint8_t active = model.driveProfiles.activeProfile < DRIVE_PROFILE_COUNT
        ? model.driveProfiles.activeProfile
        : 0;
    snprintf(
        labels[0], sizeof(labels[0]),
        "ACTIVE  %s", SurfaceSetupView_profileName(active)
    );
    items[0] = labels[0];
    for (uint8_t profile = 0; profile < DRIVE_PROFILE_COUNT; profile++) {
        snprintf(
            labels[profile + 1], sizeof(labels[profile + 1]),
            "%c PROFILE %u  %s",
            active == profile ? '*' : ' ',
            profile + 1,
            SurfaceSetupView_profileName(profile)
        );
        items[profile + 1] = labels[profile + 1];
    }
    UiManager_showMenuList(
        "DRIVE PROFILES",
        "PER MODEL / LIVE RESPONSE",
        items,
        DRIVE_PROFILE_COUNT + 1,
        selected,
        "ACTIVE CYCLES IN PLACE  /  OPEN TO TUNE"
    );
}

void SurfaceSetupView_showProfileEdit(
    const ModelConfig &model,
    uint8_t profile,
    int selected
) {
    static char labels[4][40];
    static const char *items[4];
    const DriveProfileConfig &config = model.driveProfiles.profiles[profile];
    snprintf(labels[0], sizeof(labels[0]), "STEERING RATE  %u%%",
        config.steeringRatePercent);
    snprintf(labels[1], sizeof(labels[1]), "STEERING EXPO  %+d%%",
        config.steeringExpoPercent);
    snprintf(labels[2], sizeof(labels[2]), "THROTTLE RATE  %u%%",
        config.throttleRatePercent);
    snprintf(labels[3], sizeof(labels[3]), "THROTTLE EXPO  %+d%%",
        config.throttleExpoPercent);
    for (int row = 0; row < 4; row++) items[row] = labels[row];

    UiManager_showMenuList(
        "PROFILE RESPONSE",
        SurfaceSetupView_profileName(profile),
        items,
        4,
        selected,
        "LEFT / RIGHT ADJUST 5%  /  LIVE PREVIEW"
    );
}

void SurfaceSetupView_showFourWheelSteer(
    const ModelConfig &model,
    int selected
) {
    static char labels[5][42];
    static const char *items[5];
    const FourWheelSteerConfig &config = model.fourWheelSteer;
    snprintf(labels[0], sizeof(labels[0]), "4WS  %s",
        config.enabled ? "ENABLED" : "DISABLED");
    snprintf(labels[1], sizeof(labels[1]), "MODE  %s",
        fourWsModeName(config.mode));
    snprintf(labels[2], sizeof(labels[2]), "FRONT OUTPUT  CH%02u",
        config.frontChannel + 1);
    snprintf(labels[3], sizeof(labels[3]), "REAR OUTPUT  CH%02u",
        config.rearChannel + 1);
    snprintf(labels[4], sizeof(labels[4]), "REAR RATE  %u%%",
        config.rearRatePercent);
    for (int row = 0; row < 5; row++) items[row] = labels[row];

    UiManager_showMenuList(
        "4WS STEERING",
        config.enabled ? "DYNAMIC OUTPUT CONTROL" : "OFF",
        items,
        5,
        selected,
        "OUTPUTS MUST BE DIFFERENT  /  LIVE PREVIEW"
    );
}
