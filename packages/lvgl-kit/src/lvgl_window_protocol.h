#ifndef LVGL_WINDOW_PROTOCOL_H
#define LVGL_WINDOW_PROTOCOL_H
#include <stdint.h>
#define LVGL_WINDOW_PROTOCOL_MAGIC 0x4C56474Du
#define LVGL_WINDOW_PROTOCOL_VERSION 1u
#define LVGL_WINDOW_SURFACE_MAGIC 0x4C565346u
#define LVGL_WINDOW_SURFACE_VERSION 1u
#define LVGL_WINDOW_TEXT_CAPACITY 96u
#define LVGL_WINDOW_MAX_WINDOWS 8u
#define LVGL_WINDOW_MAX_WIDTH 640u
#define LVGL_WINDOW_MAX_HEIGHT 480u
enum lvgl_window_message_type {
    LVGL_WINDOW_MSG_CREATE = 1,
    LVGL_WINDOW_MSG_PRESENT = 2,
    LVGL_WINDOW_MSG_CLOSE = 3,
    LVGL_WINDOW_MSG_MINIMIZE = 4,
    LVGL_WINDOW_MSG_RESTORE = 5,
    LVGL_WINDOW_MSG_REPLY = 6,
    LVGL_WINDOW_MSG_EVENT_KEY = 7,
    LVGL_WINDOW_MSG_EVENT_POINTER = 8,
    LVGL_WINDOW_MSG_EVENT_CLOSE = 9
};
struct lvgl_window_surface {
    uint32_t magic;
    uint32_t version;
    uint32_t width;
    uint32_t height;
    uint32_t stride;
    uint32_t window_width;
    uint32_t window_height;
    uint32_t reserved;
    uint16_t pixels[];
};
struct lvgl_window_message {
    uint32_t magic;
    uint16_t version;
    uint16_t type;
    uint32_t sequence;
    int32_t status;
    uint32_t width;
    uint32_t height;
    uint32_t code;
    uint32_t buttons;
    int32_t value;
    int32_t x;
    int32_t y;
    uint64_t ticks;
    char text[LVGL_WINDOW_TEXT_CAPACITY];
};
#endif
