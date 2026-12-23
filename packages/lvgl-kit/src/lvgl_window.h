#ifndef LVGL_WINDOW_H
#define LVGL_WINDOW_H
#include "lvgl.h"
#include "lvgl_window_protocol.h"
#define LVGL_WINDOW_INPUT_QUEUE 32u
struct lvgl_window_input_event {
    uint64_t ticks;
    uint32_t code;
    uint32_t buttons;
    int32_t value;
    int32_t x;
    int32_t y;
};
struct lvgl_window {
    uint64_t server_pid;
    int64_t surface_handle;
    struct lvgl_window_surface *surface;
    uint16_t *render_buffer;
    uint32_t width;
    uint32_t height;
    uint32_t max_width;
    uint32_t max_height;
    uint32_t sequence;
    int32_t pointer_x;
    int32_t pointer_y;
    uint32_t pointer_buttons;
    uint8_t connected;
    uint8_t close_requested;
    uint8_t shift_down;
    uint8_t key_head;
    uint8_t key_tail;
    uint8_t pointer_head;
    uint8_t pointer_tail;
    struct lvgl_window_input_event key_events[LVGL_WINDOW_INPUT_QUEUE];
    struct lvgl_window_input_event pointer_events[LVGL_WINDOW_INPUT_QUEUE];
    lv_display_t *display;
    lv_indev_t *pointer_indev;
    lv_indev_t *keyboard_indev;
    lv_group_t *keyboard_group;
};
int lvgl_window_open(struct lvgl_window *window, int argc, char **argv, const char *title, uint32_t width, uint32_t height);
int lvgl_window_poll(struct lvgl_window *window);
void lvgl_window_process(struct lvgl_window *window);
int lvgl_window_minimize(struct lvgl_window *window);
int lvgl_window_restore(struct lvgl_window *window);
int lvgl_window_close(struct lvgl_window *window);
int lvgl_window_should_close(const struct lvgl_window *window);
lv_display_t *lvgl_window_get_display(const struct lvgl_window *window);
lv_group_t *lvgl_window_get_keyboard_group(const struct lvgl_window *window);
#endif
