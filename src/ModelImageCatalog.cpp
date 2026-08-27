#include "ModelImageCatalog.h"

#include "DashboardAssets.h"

namespace {

// Keep the original six image IDs stable. Only the approved newer vehicles are added below.
const ModelImageId SELECTABLE[MODEL_IMAGE_SELECTABLE_COUNT] = {
    MODEL_IMAGE_BUGGY,
    MODEL_IMAGE_TOURING,
    MODEL_IMAGE_SHORT_COURSE,
    MODEL_IMAGE_MONSTER,
    MODEL_IMAGE_CRAWLER,
    MODEL_IMAGE_BOAT,
    MODEL_IMAGE_MODERN_BOAT,
    MODEL_IMAGE_BEAST_BLUE,
    MODEL_IMAGE_PREMIUM_DRIFT
};

ModelImageId resolveLocked(ModelImageId imageId) {
    switch (imageId) {
        case MODEL_IMAGE_BUGGY:
        case MODEL_IMAGE_TOURING:
        case MODEL_IMAGE_SHORT_COURSE:
        case MODEL_IMAGE_MONSTER:
        case MODEL_IMAGE_CRAWLER:
        case MODEL_IMAGE_BOAT:
        case MODEL_IMAGE_MODERN_BOAT:
        case MODEL_IMAGE_BEAST_BLUE:
        case MODEL_IMAGE_PREMIUM_DRIFT:
            return imageId;
        // Migrate older experimental selections to the closest original
        // profile without dereferencing an image that is no longer linked.
        case MODEL_IMAGE_DRIFT:
        case MODEL_IMAGE_MODERN_TOURING:
        case MODEL_IMAGE_MODERN_RALLY:
            return MODEL_IMAGE_TOURING;
        case MODEL_IMAGE_MODERN_BUGGY:
        case MODEL_IMAGE_MODERN_BLUE_BUGGY:
            return MODEL_IMAGE_BUGGY;
        case MODEL_IMAGE_MODERN_BASH_MONSTER:
        case MODEL_IMAGE_MODERN_MONSTER:
            return MODEL_IMAGE_MONSTER;
        case MODEL_IMAGE_MODERN_SHORT_COURSE:
            return MODEL_IMAGE_SHORT_COURSE;
        case MODEL_IMAGE_MODERN_TRAIL_TRUCK:
        case MODEL_IMAGE_MODERN_CRAWLER:
            return MODEL_IMAGE_CRAWLER;
        default: return MODEL_IMAGE_BUGGY;
    }
}

}  // namespace

ModelImageId ModelImageCatalog_sanitize(ModelImageId imageId) {
    return resolveLocked(imageId);
}

bool ModelImageCatalog_isSelectable(ModelImageId imageId) {
    for (ModelImageId candidate : SELECTABLE) {
        if (candidate == imageId) return true;
    }
    return false;
}

int ModelImageCatalog_selectableIndex(ModelImageId imageId) {
    const ModelImageId resolved = resolveLocked(imageId);
    for (int index = 0; index < MODEL_IMAGE_SELECTABLE_COUNT; index++) {
        if (SELECTABLE[index] == resolved) return index;
    }
    return 0;
}

ModelImageId ModelImageCatalog_selectableAt(int index) {
    index %= MODEL_IMAGE_SELECTABLE_COUNT;
    if (index < 0) index += MODEL_IMAGE_SELECTABLE_COUNT;
    return SELECTABLE[index];
}

ModelImageId ModelImageCatalog_cycle(ModelImageId imageId, int direction) {
    return ModelImageCatalog_selectableAt(
        ModelImageCatalog_selectableIndex(imageId) + direction
    );
}

const char *ModelImageCatalog_name(ModelImageId imageId) {
    switch (resolveLocked(imageId)) {
        case MODEL_IMAGE_TOURING: return "TOURING CAR";
        case MODEL_IMAGE_SHORT_COURSE: return "SHORT COURSE";
        case MODEL_IMAGE_MONSTER: return "MONSTER TRUCK";
        case MODEL_IMAGE_CRAWLER: return "ROCK CRAWLER";
        case MODEL_IMAGE_BOAT: return "SPEED BOAT";
        case MODEL_IMAGE_MODERN_BOAT: return "MODERN BOAT";
        case MODEL_IMAGE_BEAST_BLUE: return "BLUE BEAST";
        case MODEL_IMAGE_PREMIUM_DRIFT: return "PREMIUM DRIFT";
        default: return "RACE BUGGY";
    }
}

const lv_image_dsc_t *ModelImageCatalog_image(ModelImageId imageId) {
    switch (resolveLocked(imageId)) {
        case MODEL_IMAGE_TOURING: return &sourceTxDashboardTouring;
        case MODEL_IMAGE_SHORT_COURSE: return &sourceTxDashboardShortCourse;
        case MODEL_IMAGE_MONSTER: return &sourceTxDashboardMonster;
        case MODEL_IMAGE_CRAWLER: return &sourceTxDashboardCrawler;
        case MODEL_IMAGE_BOAT: return &sourceTxDashboardBoat;
        case MODEL_IMAGE_MODERN_BOAT: return &sourceTxDashboardModernBoat;
        case MODEL_IMAGE_BEAST_BLUE: return &sourceTxDashboardBeastBlue;
        case MODEL_IMAGE_PREMIUM_DRIFT:
            return &sourceTxDashboardPremiumDrift;
        default: return &sourceTxDashboardBuggy;
    }
}
