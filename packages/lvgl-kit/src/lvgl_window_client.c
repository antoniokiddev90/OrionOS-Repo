#include "lvgl_window.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/shm.h>
#include <sys/wait.h>
#include <unistd.h>
static struct lvgl_window *active_window;
static uint32_t window_tick_ms(void) { return (uint32_t)(getticks() * 10u); }
static int parse_number(const char **cursor, uint64_t *value) {
    const char *position = *cursor;
    if (*position < '0' || *position > '9') return -1;
    uint64_t result = 0;
    while (*position >= '0' && *position <= '9') {
        uint32_t digit = (uint32_t)(*position - '0');
        if (result > (UINT64_MAX - digit) / 10) return -1;
        result = result * 10 + digit;
        ++position;
    }
    *cursor = position;
    *value = result;
    return 0;
}
static int parse_marker(struct lvgl_window *window, const char *marker) {
    const char *cursor = marker;
    uint64_t server_pid = 0;
    uint64_t handle = 0;
    uint64_t width = 0;
    uint64_t height = 0;
    if (parse_number(&cursor, &server_pid) != 0 || *cursor++ != ',' ||
        parse_number(&cursor, &handle) != 0 || *cursor++ != ',' ||
        parse_number(&cursor, &width) != 0 || *cursor++ != ',' ||
        parse_number(&cursor, &height) != 0 || *cursor ||
        !server_pid || !handle || !width || !height ||
        width > LVGL_WINDOW_MAX_WIDTH || height > LVGL_WINDOW_MAX_HEIGHT) return -1;
    void *mapping = shm_map((orion_shm_handle_t)handle);
    if (mapping == MAP_FAILED) return -1;
    struct lvgl_window_surface *surface = (struct lvgl_window_surface *)mapping;
    if (surface->magic != LVGL_WINDOW_SURFACE_MAGIC ||
        surface->version != LVGL_WINDOW_SURFACE_VERSION ||
        surface->width != width || surface->height != height ||
        surface->stride < surface->width) {
        (void)munmap(mapping, sizeof(*surface) + (size_t)width * height * sizeof(uint16_t));
        (void)shm_close((orion_shm_handle_t)handle);
        return -1;
    }
    window->server_pid = server_pid;
    window->surface_handle = (int64_t)handle;
    window->surface = surface;
    window->max_width = (uint32_t)width;
    window->max_height = (uint32_t)height;
    window->connected = 1;
    return 0;
}
static void queue_key(struct lvgl_window *window, const struct lvgl_window_message *message) {
    if (message->code == 0x2A || message->code == 0x36) {
        window->shift_down = message->value != 0;
        return;
    }
    uint8_t next = (uint8_t)((window->key_head + 1u) % LVGL_WINDOW_INPUT_QUEUE);
    if (next == window->key_tail) window->key_tail = (uint8_t)((window->key_tail + 1u) % LVGL_WINDOW_INPUT_QUEUE);
    struct lvgl_window_input_event *event = &window->key_events[window->key_head];
    event->ticks = message->ticks;
    event->code = message->code;
    event->value = message->value;
    event->x = 0;
    event->y = 0;
    event->buttons = 0;
    window->key_head = next;
}
static void queue_pointer(struct lvgl_window *window, const struct lvgl_window_message *message) {
    uint8_t next = (uint8_t)((window->pointer_head + 1u) % LVGL_WINDOW_INPUT_QUEUE);
    if (next == window->pointer_tail) window->pointer_tail = (uint8_t)((window->pointer_tail + 1u) % LVGL_WINDOW_INPUT_QUEUE);
    struct lvgl_window_input_event *event = &window->pointer_events[window->pointer_head];
    event->ticks = message->ticks;
    event->code = 0;
    event->value = 0;
    event->x = message->x;
    event->y = message->y;
    event->buttons = message->buttons;
    window->pointer_head = next;
}
static int collect_events(struct lvgl_window *window) {
    if (!window || !window->connected) return -1;
    int processed = 0;
    struct lvgl_window_message message;
    uint64_t sender = 0;
    long amount;
    while ((amount = orion_ipc_try_receive(window->server_pid, &message, sizeof(message), &sender)) > 0) {
        if (amount != (long)sizeof(message) || sender != window->server_pid ||
            message.magic != LVGL_WINDOW_PROTOCOL_MAGIC ||
            message.version != LVGL_WINDOW_PROTOCOL_VERSION) continue;
        if (message.type == LVGL_WINDOW_MSG_EVENT_KEY) queue_key(window, &message);
        else if (message.type == LVGL_WINDOW_MSG_EVENT_POINTER) queue_pointer(window, &message);
        else if (message.type == LVGL_WINDOW_MSG_EVENT_CLOSE) window->close_requested = 1;
        ++processed;
    }
    return processed;
}
static void queue_event_message(struct lvgl_window *window, const struct lvgl_window_message *message) {
    if (message->magic != LVGL_WINDOW_PROTOCOL_MAGIC || message->version != LVGL_WINDOW_PROTOCOL_VERSION) return;
    if (message->type == LVGL_WINDOW_MSG_EVENT_KEY) queue_key(window, message);
    else if (message->type == LVGL_WINDOW_MSG_EVENT_POINTER) queue_pointer(window, message);
    else if (message->type == LVGL_WINDOW_MSG_EVENT_CLOSE) window->close_requested = 1;
}
static int window_rpc(struct lvgl_window *window, struct lvgl_window_message *request) {
    if (!window || !window->connected || !request) return -1;
    request->magic = LVGL_WINDOW_PROTOCOL_MAGIC;
    request->version = LVGL_WINDOW_PROTOCOL_VERSION;
    request->sequence = ++window->sequence;
    if (!request->sequence) request->sequence = ++window->sequence;
    if (orion_ipc_send(window->server_pid, request, sizeof(*request)) != (long)sizeof(*request)) return -1;
    for (;;) {
        struct lvgl_window_message response;
        uint64_t sender = 0;
        long amount = orion_ipc_receive(window->server_pid, &response, sizeof(response), &sender);
        if (amount != (long)sizeof(response) || sender != window->server_pid ||
            response.magic != LVGL_WINDOW_PROTOCOL_MAGIC ||
            response.version != LVGL_WINDOW_PROTOCOL_VERSION) return -1;
        if (response.type == LVGL_WINDOW_MSG_EVENT_KEY ||
            response.type == LVGL_WINDOW_MSG_EVENT_POINTER ||
            response.type == LVGL_WINDOW_MSG_EVENT_CLOSE) {
            queue_event_message(window, &response);
            continue;
        }
        if (response.type != LVGL_WINDOW_MSG_REPLY || response.sequence != request->sequence) continue;
        return response.status == 0 ? 0 : -1;
    }
}
static uint32_t translate_key(const struct lvgl_window *window, uint32_t code) {
    if (code == 0x01) return LV_KEY_ESC;
    if (code == 0x0E) return LV_KEY_BACKSPACE;
    if (code == 0x0F) return LV_KEY_NEXT;
    if (code == 0x1C) return LV_KEY_ENTER;
    if (code == 0x148) return LV_KEY_UP;
    if (code == 0x150) return LV_KEY_DOWN;
    if (code == 0x14B) return LV_KEY_LEFT;
    if (code == 0x14D) return LV_KEY_RIGHT;
    if (code >= 0x02 && code <= 0x0B) {
        static const char shifted[] = "!@#$%^&*()";
        if (window->shift_down) return shifted[code - 0x02];
        return code == 0x0B ? '0' : '1' + code - 0x02;
    }
    if (code >= 0x10 && code <= 0x19) {
        char value = "qwertyuiop"[code - 0x10];
        return window->shift_down ? (uint32_t)(value - 'a' + 'A') : (uint32_t)value;
    }
    if (code >= 0x1E && code <= 0x26) {
        char value = "asdfghjkl"[code - 0x1E];
        return window->shift_down ? (uint32_t)(value - 'a' + 'A') : (uint32_t)value;
    }
    if (code >= 0x2C && code <= 0x32) {
        char value = "zxcvbnm"[code - 0x2C];
        return window->shift_down ? (uint32_t)(value - 'a' + 'A') : (uint32_t)value;
    }
    if (code == 0x39) return ' ';
    return 0;
}
static void read_pointer(lv_indev_t *indev, lv_indev_data_t *data) {
    struct lvgl_window *window = (struct lvgl_window *)lv_indev_get_user_data(indev);
    if (!window) return;
    (void)collect_events(window);
    if (window->pointer_tail != window->pointer_head) {
        struct lvgl_window_input_event *event = &window->pointer_events[window->pointer_tail];
        window->pointer_x = event->x;
        window->pointer_y = event->y;
        window->pointer_buttons = event->buttons;
        window->pointer_tail = (uint8_t)((window->pointer_tail + 1u) % LVGL_WINDOW_INPUT_QUEUE);
    }
    data->point.x = (lv_coord_t)window->pointer_x;
    data->point.y = (lv_coord_t)window->pointer_y;
    data->state = window->pointer_buttons & 1u ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    data->continue_reading = window->pointer_tail != window->pointer_head;
}
static void read_keyboard(lv_indev_t *indev, lv_indev_data_t *data) {
    struct lvgl_window *window = (struct lvgl_window *)lv_indev_get_user_data(indev);
    if (!window) return;
    (void)collect_events(window);
    data->state = LV_INDEV_STATE_RELEASED;
    data->key = 0;
    if (window->key_tail != window->key_head) {
        struct lvgl_window_input_event *event = &window->key_events[window->key_tail];
        data->key = translate_key(window, event->code);
        data->state = event->value ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        window->key_tail = (uint8_t)((window->key_tail + 1u) % LVGL_WINDOW_INPUT_QUEUE);
    }
    data->continue_reading = window->key_tail != window->key_head;
}
static void flush_window(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) {
    struct lvgl_window *window = active_window;
    if (window && window->connected) {
        const uint16_t *source = (const uint16_t *)pixels;
        size_t area_width = (size_t)(area->x2 - area->x1 + 1);
        for (int32_t y = area->y1; y <= area->y2; ++y) {
            size_t source_offset = (size_t)(y - area->y1) * area_width;
            size_t destination_offset = (size_t)y * window->surface->stride + (size_t)area->x1;
            memcpy(window->surface->pixels + destination_offset, source + source_offset, area_width * sizeof(uint16_t));
        }
        struct lvgl_window_message request;
        memset(&request, 0, sizeof(request));
        request.type = LVGL_WINDOW_MSG_PRESENT;
        if (window_rpc(window, &request) != 0) window->close_requested = 1;
    }
    lv_display_flush_ready(display);
}
int lvgl_window_open(struct lvgl_window *window, int argc, char **argv, const char *title, uint32_t width, uint32_t height) {
    if (!window || !argv || !title || !width || !height) return -1;
    memset(window, 0, sizeof(*window));
    const char *prefix = "--lvgl-window=";
    size_t prefix_length = strlen(prefix);
    int found = 0;
    for (int i = 1; i < argc; ++i) {
        if (strncmp(argv[i], prefix, prefix_length) == 0) {
            if (parse_marker(window, argv[i] + prefix_length) != 0) return -1;
            found = 1;
            break;
        }
    }
    if (!found || width > window->max_width || height > window->max_height) {
        if (window->connected) (void)shm_close((orion_shm_handle_t)window->surface_handle);
        window->connected = 0;
        return -1;
    }
    window->width = width;
    window->height = height;
    window->surface->window_width = width;
    window->surface->window_height = height;
    struct lvgl_window_message request;
    memset(&request, 0, sizeof(request));
    request.type = LVGL_WINDOW_MSG_CREATE;
    request.width = width;
    request.height = height;
    strncpy(request.text, title, sizeof(request.text) - 1);
    if (window_rpc(window, &request) != 0) {
        (void)shm_close((orion_shm_handle_t)window->surface_handle);
        window->connected = 0;
        return -1;
    }
    active_window = window;
    lv_init();
    lv_tick_set_cb(window_tick_ms);
    size_t buffer_size = (size_t)window->width * window->height * sizeof(uint16_t);
    window->render_buffer = (uint16_t *)malloc(buffer_size);
    if (!window->render_buffer) {
        (void)lvgl_window_close(window);
        return -1;
    }
    window->display = lv_display_create((int32_t)width, (int32_t)height);
    if (!window->display) {
        (void)lvgl_window_close(window);
        return -1;
    }
    lv_display_set_color_format(window->display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(window->display, flush_window);
    lv_display_set_buffers(window->display, window->render_buffer, NULL, buffer_size, LV_DISPLAY_RENDER_MODE_FULL);
    window->keyboard_group = lv_group_create();
    window->pointer_indev = lv_indev_create();
    if (window->pointer_indev) {
        lv_indev_set_type(window->pointer_indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(window->pointer_indev, read_pointer);
        lv_indev_set_user_data(window->pointer_indev, window);
        lv_indev_set_display(window->pointer_indev, window->display);
    }
    window->keyboard_indev = lv_indev_create();
    if (window->keyboard_indev) {
        lv_indev_set_type(window->keyboard_indev, LV_INDEV_TYPE_KEYPAD);
        lv_indev_set_read_cb(window->keyboard_indev, read_keyboard);
        lv_indev_set_user_data(window->keyboard_indev, window);
        lv_indev_set_group(window->keyboard_indev, window->keyboard_group);
        lv_indev_set_display(window->keyboard_indev, window->display);
    }
    (void)collect_events(window);
    return 0;
}
int lvgl_window_poll(struct lvgl_window *window) { return collect_events(window); }
void lvgl_window_process(struct lvgl_window *window) {
    if (!window || !window->connected) return;
    (void)collect_events(window);
    lv_timer_handler();
    sched_yield();
}
static int window_control(struct lvgl_window *window, uint16_t type) {
    struct lvgl_window_message request;
    memset(&request, 0, sizeof(request));
    request.type = type;
    return window_rpc(window, &request);
}
int lvgl_window_minimize(struct lvgl_window *window) { return window_control(window, LVGL_WINDOW_MSG_MINIMIZE); }
int lvgl_window_restore(struct lvgl_window *window) { return window_control(window, LVGL_WINDOW_MSG_RESTORE); }
int lvgl_window_close(struct lvgl_window *window) {
    if (!window) return -1;
    int result = window->connected ? window_control(window, LVGL_WINDOW_MSG_CLOSE) : 0;
    if (window->pointer_indev) lv_indev_delete(window->pointer_indev);
    if (window->keyboard_indev) lv_indev_delete(window->keyboard_indev);
    if (window->keyboard_group) lv_group_delete(window->keyboard_group);
    if (window->display) lv_display_delete(window->display);
    free(window->render_buffer);
    window->render_buffer = NULL;
    if (window->surface) {
        (void)munmap(window->surface, sizeof(*window->surface) + (size_t)window->max_width * window->max_height * sizeof(uint16_t));
        window->surface = NULL;
    }
    if (window->surface_handle > 0) (void)shm_close((orion_shm_handle_t)window->surface_handle);
    if (active_window == window) active_window = NULL;
    window->connected = 0;
    return result;
}
int lvgl_window_should_close(const struct lvgl_window *window) { return !window || window->close_requested; }
lv_display_t *lvgl_window_get_display(const struct lvgl_window *window) { return window ? window->display : NULL; }
lv_group_t *lvgl_window_get_keyboard_group(const struct lvgl_window *window) { return window ? window->keyboard_group : NULL; }
