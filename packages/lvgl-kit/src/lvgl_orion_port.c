#include "lvgl_orion.h"
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/framebuffer.h>
#include <sys/input.h>
#include <sys/ioctl.h>
#include <unistd.h>
static struct orion_fb_info screen_info;
static int framebuffer_fd = -1;
static int keyboard_fd = -1;
static int mouse_fd = -1;
static uint8_t *line_buffer;
static int32_t pointer_x;
static int32_t pointer_y;
static uint32_t pointer_buttons;
static int port_initialized;
static int display_suspended;
static int port_running;
static lv_display_t *orion_display;
static lv_group_t *keyboard_group;
static lv_indev_t *pointer_indev;
static lv_indev_t *keyboard_indev;
static lvgl_orion_key_cb_t key_callback;
static uint16_t draw_buffer[16384];
static uint32_t orion_tick_ms(void) { return (uint32_t)(getticks() * 10u); }
static uint32_t scale_component(uint32_t value, uint32_t bits) {
    if (!bits) return 0;
    uint64_t maximum = (1ULL << bits) - 1;
    return (uint32_t)(((uint64_t)value * maximum + 127) / 255);
}
static uint32_t map_color(uint16_t value) {
    uint32_t red = ((value >> 11) & 31u) * 255u / 31u;
    uint32_t green = ((value >> 5) & 63u) * 255u / 63u;
    uint32_t blue = (value & 31u) * 255u / 31u;
    if (screen_info.type == ORION_FB_TYPE_INDEXED) return (red * 77u + green * 150u + blue * 29u) >> 8;
    return (scale_component(red, screen_info.red_mask_size) << screen_info.red_field_position) |
           (scale_component(green, screen_info.green_mask_size) << screen_info.green_field_position) |
           (scale_component(blue, screen_info.blue_mask_size) << screen_info.blue_field_position);
}
static void flush_display(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) {
    int32_t x1 = area->x1 < 0 ? 0 : area->x1;
    int32_t y1 = area->y1 < 0 ? 0 : area->y1;
    int32_t x2 = area->x2 >= (int32_t)screen_info.width ? (int32_t)screen_info.width - 1 : area->x2;
    int32_t y2 = area->y2 >= (int32_t)screen_info.height ? (int32_t)screen_info.height - 1 : area->y2;
    uint32_t bytes_per_pixel = (screen_info.bits_per_pixel + 7) / 8;
    uint32_t area_width = (uint32_t)(area->x2 - area->x1 + 1);
    uint32_t row_size = (uint32_t)(x2 - x1 + 1) * bytes_per_pixel;
    if (x2 < x1 || y2 < y1 || row_size > screen_info.pitch) {
        lv_display_flush_ready(display);
        return;
    }
    uint16_t *colors = (uint16_t *)pixels;
    for (int32_t y = y1; y <= y2; ++y) {
        for (int32_t x = x1; x <= x2; ++x) {
            size_t source_index = (size_t)(y - area->y1) * area_width + (size_t)(x - area->x1);
            uint32_t encoded = map_color(colors[source_index]);
            size_t destination_index = (size_t)(x - x1) * bytes_per_pixel;
            for (uint32_t byte = 0; byte < bytes_per_pixel; ++byte)
                line_buffer[destination_index + byte] = (uint8_t)(encoded >> (byte * 8));
        }
        uint64_t offset = (uint64_t)y * screen_info.pitch + (uint64_t)x1 * bytes_per_pixel;
        if (lseek(framebuffer_fd, (off_t)offset, SEEK_SET) < 0 || write(framebuffer_fd, line_buffer, row_size) != (ssize_t)row_size) break;
    }
    lv_display_flush_ready(display);
}
static void read_pointer(lv_indev_t *indev, lv_indev_data_t *data) {
    (void)indev;
    struct orion_input_event events[8];
    if (mouse_fd >= 0) {
        ssize_t amount = read(mouse_fd, events, sizeof(events));
        if (amount > 0) {
            size_t count = (size_t)amount / sizeof(events[0]);
            for (size_t i = 0; i < count; ++i) {
                if (events[i].type != ORION_INPUT_EVENT_MOUSE) continue;
                pointer_x += events[i].x;
                pointer_y += events[i].y;
                if (pointer_x < 0) pointer_x = 0;
                if (pointer_y < 0) pointer_y = 0;
                if (pointer_x >= (int32_t)screen_info.width) pointer_x = (int32_t)screen_info.width - 1;
                if (pointer_y >= (int32_t)screen_info.height) pointer_y = (int32_t)screen_info.height - 1;
                pointer_buttons = events[i].buttons;
            }
        }
    }
    data->point.x = (lv_coord_t)pointer_x;
    data->point.y = (lv_coord_t)pointer_y;
    data->state = pointer_buttons & 1u ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}
static uint32_t translate_key(uint16_t code) {
    if (code == 0x01) return LV_KEY_ESC;
    if (code == 0x0E) return LV_KEY_BACKSPACE;
    if (code == 0x0F) return LV_KEY_NEXT;
    if (code == 0x1C) return LV_KEY_ENTER;
    if (code == 0x148) return LV_KEY_UP;
    if (code == 0x150) return LV_KEY_DOWN;
    if (code == 0x14B) return LV_KEY_LEFT;
    if (code == 0x14D) return LV_KEY_RIGHT;
    if (code >= 0x02 && code <= 0x0B) return code == 0x0B ? '0' : '1' + code - 0x02;
    if (code >= 0x10 && code <= 0x19) return "qwertyuiop"[code - 0x10];
    if (code >= 0x1E && code <= 0x26) return "asdfghjkl"[code - 0x1E];
    if (code >= 0x2C && code <= 0x32) return "zxcvbnm"[code - 0x2C];
    if (code == 0x39) return ' ';
    return 0;
}
static void read_keyboard(lv_indev_t *indev, lv_indev_data_t *data) {
    (void)indev;
    data->state = LV_INDEV_STATE_RELEASED;
    if (keyboard_fd < 0) return;
    struct orion_input_event event;
    ssize_t amount = read(keyboard_fd, &event, sizeof(event));
    if (amount == (ssize_t)sizeof(event) && event.type == ORION_INPUT_EVENT_KEY) {
        if (key_callback) key_callback(event.code, event.value, event.ticks);
        data->key = translate_key(event.code);
        data->state = event.value ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        data->continue_reading = 1;
    }
}
static void release_resources(void) {
    if (keyboard_fd >= 0) close(keyboard_fd);
    if (mouse_fd >= 0) close(mouse_fd);
    keyboard_fd = -1;
    mouse_fd = -1;
    if (framebuffer_fd >= 0) {
        if (!display_suspended) ioctl(framebuffer_fd, ORION_FB_IOCTL_ENABLE, NULL);
        close(framebuffer_fd);
    }
    framebuffer_fd = -1;
    free(line_buffer);
    line_buffer = NULL;
    display_suspended = 0;
    port_initialized = 0;
    port_running = 0;
    orion_display = NULL;
    keyboard_group = NULL;
    pointer_indev = NULL;
    keyboard_indev = NULL;
    key_callback = NULL;
}
int lvgl_orion_init(void) {
    if (port_initialized || geteuid() == 0 || getegid() != ORION_VIDEO_GID) {
        puts("lvgl-orion: requires a non-root process in the video group");
        return -1;
    }
    framebuffer_fd = open("/dev/fb0", O_RDWR);
    if (framebuffer_fd < 0 || ioctl(framebuffer_fd, ORION_FB_IOCTL_GET_INFO, &screen_info) != 0 ||
        !screen_info.width || !screen_info.height || !screen_info.pitch || screen_info.pitch > 1048576u) {
        puts("lvgl-orion: cannot initialize framebuffer");
        release_resources();
        return -1;
    }
    line_buffer = (uint8_t *)malloc(screen_info.pitch);
    if (!line_buffer || ioctl(framebuffer_fd, ORION_FB_IOCTL_DISABLE, NULL) != 0) {
        puts("lvgl-orion: cannot prepare display buffers");
        release_resources();
        return -1;
    }
    pointer_x = (int32_t)(screen_info.width / 2);
    pointer_y = (int32_t)(screen_info.height / 2);
    keyboard_fd = open(ORION_INPUT_KEYBOARD_PATH, O_RDONLY | O_NONBLOCK);
    mouse_fd = open(ORION_INPUT_MOUSE_PATH, O_RDONLY | O_NONBLOCK);
    lv_init();
    lv_tick_set_cb(orion_tick_ms);
    keyboard_group = lv_group_create();
    orion_display = lv_display_create((int32_t)screen_info.width, (int32_t)screen_info.height);
    if (!orion_display) {
        puts("lvgl-orion: cannot create display");
        release_resources();
        return -1;
    }
    lv_display_set_color_format(orion_display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(orion_display, flush_display);
    lv_display_set_buffers(orion_display, draw_buffer, NULL, sizeof(draw_buffer), LV_DISPLAY_RENDER_MODE_PARTIAL);
    pointer_indev = lv_indev_create();
    if (pointer_indev) {
        lv_indev_set_type(pointer_indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(pointer_indev, read_pointer);
    }
    keyboard_indev = lv_indev_create();
    if (keyboard_indev) {
        lv_indev_set_type(keyboard_indev, LV_INDEV_TYPE_KEYPAD);
        lv_indev_set_read_cb(keyboard_indev, read_keyboard);
        if (keyboard_group) lv_indev_set_group(keyboard_indev, keyboard_group);
    }
    display_suspended = 0;
    port_initialized = 1;
    port_running = 1;
    return 0;
}
void lvgl_orion_shutdown(void) {
    if (port_initialized || framebuffer_fd >= 0 || keyboard_fd >= 0 || mouse_fd >= 0) release_resources();
}
void lvgl_orion_step(void) {
    if (!port_initialized || !port_running) return;
    lv_timer_handler();
    sched_yield();
}
void lvgl_orion_run(void) {
    while (port_running) lvgl_orion_step();
}
void lvgl_orion_stop(void) { port_running = 0; }
void lvgl_orion_set_key_callback(lvgl_orion_key_cb_t callback) { key_callback = callback; }
void lvgl_orion_set_pointer_cursor(lv_obj_t *cursor) {
    if (pointer_indev) lv_indev_set_cursor(pointer_indev, cursor);
}
void lvgl_orion_set_keyboard_navigation(int enabled) {
    if (keyboard_indev) lv_indev_set_group(keyboard_indev, enabled ? keyboard_group : NULL);
}
int lvgl_orion_suspend_display(void) {
    if (framebuffer_fd < 0) return -1;
    if (display_suspended) return 0;
    if (ioctl(framebuffer_fd, ORION_FB_IOCTL_ENABLE, NULL) != 0) return -1;
    display_suspended = 1;
    return 0;
}
int lvgl_orion_resume_display(void) {
    if (framebuffer_fd < 0) return -1;
    if (!display_suspended) return 0;
    if (ioctl(framebuffer_fd, ORION_FB_IOCTL_DISABLE, NULL) != 0) return -1;
    display_suspended = 0;
    return 0;
}
lv_display_t *lvgl_orion_get_display(void) { return orion_display; }
lv_group_t *lvgl_orion_get_keyboard_group(void) { return keyboard_group; }
