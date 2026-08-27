#ifndef SOURCETX_LVGL_MEMORY_H
#define SOURCETX_LVGL_MEMORY_H

#include <stddef.h>
#include <esp_heap_caps.h>

// LVGL owns this pool for the lifetime of the firmware. Keep its many UI
// objects in PSRAM while the display draw buffer remains in fast internal RAM.
static inline void *SourceTx_lvglPoolAlloc(size_t size) {
    void *pool = heap_caps_malloc(
        size,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
    );

    // Fallback for compatible boards with a different PSRAM configuration.
    if (pool == NULL) {
        pool = heap_caps_malloc(
            size,
            MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT
        );
    }
    return pool;
}

#endif
