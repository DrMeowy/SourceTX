#ifndef MODEL_IMAGE_CATALOG_H
#define MODEL_IMAGE_CATALOG_H

#include <lvgl.h>

#include "Types.h"

// Selectable vehicle artwork.
static constexpr int MODEL_IMAGE_SELECTABLE_COUNT = 9;

ModelImageId ModelImageCatalog_sanitize(ModelImageId imageId);
bool ModelImageCatalog_isSelectable(ModelImageId imageId);
int ModelImageCatalog_selectableIndex(ModelImageId imageId);
ModelImageId ModelImageCatalog_selectableAt(int index);
ModelImageId ModelImageCatalog_cycle(ModelImageId imageId, int direction);
const char *ModelImageCatalog_name(ModelImageId imageId);
const lv_image_dsc_t *ModelImageCatalog_image(ModelImageId imageId);

#endif
