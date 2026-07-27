#include "ModelImageCatalog.h"

#include "DashboardAssets.h"

namespace {

const char *const NAMES[MODEL_IMAGE_COUNT] = {
    "RACE BUGGY",
    "TOURING CAR",
    "SHORT COURSE",
    "MONSTER TRUCK",
    "ROCK CRAWLER",
    "SPEED BOAT"
};

const lv_image_dsc_t *const IMAGES[MODEL_IMAGE_COUNT] = {
    &sourceTxDashboardBuggy,
    &sourceTxDashboardTouring,
    &sourceTxDashboardShortCourse,
    &sourceTxDashboardMonster,
    &sourceTxDashboardCrawler,
    &sourceTxDashboardBoat
};

}  // namespace

ModelImageId ModelImageCatalog_sanitize(ModelImageId imageId) {
    return imageId < MODEL_IMAGE_COUNT ? imageId : MODEL_IMAGE_BUGGY;
}

const char *ModelImageCatalog_name(ModelImageId imageId) {
    return NAMES[ModelImageCatalog_sanitize(imageId)];
}

const lv_image_dsc_t *ModelImageCatalog_image(ModelImageId imageId) {
    return IMAGES[ModelImageCatalog_sanitize(imageId)];
}
