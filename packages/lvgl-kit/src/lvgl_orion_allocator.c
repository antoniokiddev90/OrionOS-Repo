#include "lvgl.h"
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef union {
    size_t size;
    void *pointer;
    uint64_t alignment[2];
} lvgl_allocation_header;
void *lv_malloc_core(size_t size) {
    if (size > (size_t)-1 - sizeof(lvgl_allocation_header)) return NULL;
    lvgl_allocation_header *allocation = (lvgl_allocation_header *)malloc(sizeof(*allocation) + (size ? size : 1));
    if (!allocation) return NULL;
    allocation->size = size;
    return allocation + 1;
}
void lv_free_core(void *pointer) {
    if (pointer) free(((lvgl_allocation_header *)pointer) - 1);
}
void *lv_realloc_core(void *pointer, size_t size) {
    if (!pointer) return lv_malloc_core(size);
    if (!size) {
        lv_free_core(pointer);
        return NULL;
    }
    lvgl_allocation_header *old_allocation = ((lvgl_allocation_header *)pointer) - 1;
    void *new_pointer = lv_malloc_core(size);
    if (!new_pointer) return NULL;
    size_t copy_size = old_allocation->size < size ? old_allocation->size : size;
    memcpy(new_pointer, pointer, copy_size);
    lv_free_core(pointer);
    return new_pointer;
}
void lv_mem_init(void) {}
void lv_mem_deinit(void) {}
void lv_mem_monitor_core(lv_mem_monitor_t *monitor) {
    if (!monitor) return;
    memset(monitor, 0, sizeof(*monitor));
}
lv_result_t lv_mem_test_core(void) {
    void *allocation = lv_malloc_core(1);
    if (!allocation) return LV_RESULT_INVALID;
    lv_free_core(allocation);
    return LV_RESULT_OK;
}
