#ifndef LVGL_KIT_STRING_H
#define LVGL_KIT_STRING_H
#include_next <string.h>
#include <stdint.h>
static inline int lvgl_kit_memcmp(const void *left, const void *right, size_t size)
{
    const unsigned char *left_bytes = (const unsigned char *)left;
    const unsigned char *right_bytes = (const unsigned char *)right;
    while(size) {
        if(*left_bytes != *right_bytes) return *left_bytes < *right_bytes ? -1 : 1;
        left_bytes++;
        right_bytes++;
        size--;
    }
    return 0;
}
static inline void *lvgl_kit_memmove(void *destination, const void *source, size_t size)
{
    unsigned char *destination_bytes = (unsigned char *)destination;
    const unsigned char *source_bytes = (const unsigned char *)source;
    if(destination == source || size == 0) return destination;
    if((uintptr_t)destination_bytes < (uintptr_t)source_bytes) {
        for(size_t index = 0; index < size; index++) destination_bytes[index] = source_bytes[index];
    }
    else {
        while(size) {
            size--;
            destination_bytes[size] = source_bytes[size];
        }
    }
    return destination;
}
static inline char *lvgl_kit_strstr(const char *haystack, const char *needle)
{
    if(!*needle) return (char *)haystack;
    for(const char *start = haystack; *start; start++) {
        const char *left = start;
        const char *right = needle;
        while(*left && *right && *left == *right) {
            left++;
            right++;
        }
        if(!*right) return (char *)start;
    }
    return NULL;
}
static inline char *lvgl_kit_strrchr(const char *text, int value)
{
    const char *last = NULL;
    unsigned char target = (unsigned char)value;
    do {
        if((unsigned char)*text == target) last = text;
    } while(*text++);
    return (char *)last;
}
#define memcmp lvgl_kit_memcmp
#define memmove lvgl_kit_memmove
#define strstr lvgl_kit_strstr
#define strrchr lvgl_kit_strrchr
#endif
