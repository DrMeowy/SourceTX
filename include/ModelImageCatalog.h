#ifndef MODEL_IMAGE_CATALOG_H
#define MODEL_IMAGE_CATALOG_H

#include <lvgl.h>

#include "Types.h"

ModelImageId ModelImageCatalog_sanitize(ModelImageId imageId);
const char *ModelImageCatalog_name(ModelImageId imageId);
const lv_image_dsc_t *ModelImageCatalog_image(ModelImageId imageId);

#endif
