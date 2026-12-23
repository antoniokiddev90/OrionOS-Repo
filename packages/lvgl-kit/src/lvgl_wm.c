#include "lvgl_wm.h"
#include "lvgl_orion.h"
#include "lvgl_window_protocol.h"
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dirent.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/shm.h>
#include <sys/wait.h>
#include <unistd.h>
#define LVGL_APP_DIRECTORY "/share/lvgl-kit/applications"
#define LVGL_APP_LIMIT 24u
#define LVGL_EXEC_SIZE 160u
#define LVGL_MENU_WIDTH 232
#define LVGL_MENU_ROW_HEIGHT 28
#define LVGL_TASKBAR_HEIGHT 32
#define LVGL_TITLEBAR_HEIGHT 24
#define LVGL_RESIZE_HANDLE_SIZE 14
#define LVGL_COLOR_DESKTOP 0x131E29u
#define LVGL_COLOR_PANEL 0x19232Eu
#define LVGL_COLOR_PANEL_EDGE 0x344454u
#define LVGL_COLOR_WINDOW 0x1B2732u
#define LVGL_COLOR_TITLE 0x2B4051u
#define LVGL_COLOR_TITLE_ACTIVE 0x3C6380u
#define LVGL_COLOR_ACCENT 0x499ADBu
#define LVGL_COLOR_ACCENT_DARK 0x2B6F9Fu
#define LVGL_COLOR_TEXT 0xEAF0F5u
#define LVGL_COLOR_MUTED 0x9EADBAu
#define LVGL_COLOR_BORDER 0x435462u
#define LVGL_COLOR_RED 0xE16D68u
struct lvgl_launcher {
    char name[64];
    char executable[LVGL_EXEC_SIZE];
};
struct lvgl_wm_window {
    uint64_t pid;
    int64_t handle;
    struct lvgl_window_surface *surface;
    uint32_t max_width;
    uint32_t max_height;
    uint32_t x;
    uint32_t y;
    uint32_t app_width;
    uint32_t app_height;
    uint32_t display_width;
    uint32_t display_height;
    uint8_t used;
    uint8_t created;
    uint8_t minimized;
    uint8_t closing;
    uint8_t present_pending;
    uint8_t dragging;
    uint8_t resizing;
    uint32_t pending_sequence;
    int32_t drag_offset_x;
    int32_t drag_offset_y;
    int32_t resize_start_x;
    int32_t resize_start_y;
    uint32_t resize_start_width;
    uint32_t resize_start_height;
    char title[LVGL_WINDOW_TEXT_CAPACITY];
    lv_image_dsc_t image_descriptor;
    lv_obj_t *frame;
    lv_obj_t *titlebar;
    lv_obj_t *title_label;
    lv_obj_t *content;
    lv_obj_t *image;
    lv_obj_t *close_button;
    lv_obj_t *minimize_button;
    lv_obj_t *resize_handle;
    lv_obj_t *task_button;
    lv_obj_t *task_label;
};
static struct lvgl_launcher launchers[LVGL_APP_LIMIT];
static size_t launcher_count;
static struct lvgl_wm_window windows[LVGL_WINDOW_MAX_WINDOWS];
static lv_group_t *keyboard_group;
static lv_obj_t *desktop_screen;
static lv_obj_t *desktop_title;
static lv_obj_t *status_label;
static lv_obj_t *taskbar;
static lv_obj_t *start_button;
static lv_obj_t *start_label;
static lv_obj_t *menu;
static lv_obj_t *pointer_cursor;
static int32_t focused_window = -1;
static int32_t saved_menu_focus = -1;
static uint8_t menu_open;
static uint8_t wm_running;
static uint32_t screen_width;
static uint32_t screen_height;
static void set_status(const char *text) {
    if (status_label) lv_label_set_text(status_label, text ? text : "");
}
static void copy_text(char *destination, size_t capacity, const char *source) {
    if (!capacity) return;
    size_t used = 0;
    if (source) while (source[used] && used + 1 < capacity) {
        destination[used] = source[used];
        ++used;
    }
    destination[used] = 0;
}
static size_t text_length(const char *text) {
    size_t length = 0;
    if (text) while (text[length]) ++length;
    return length;
}
static char *trim(char *text) {
    while (*text == ' ' || *text == '\t') ++text;
    size_t length = text_length(text);
    while (length && (text[length - 1] == ' ' || text[length - 1] == '\t' || text[length - 1] == '\r')) text[--length] = 0;
    return text;
}
static int ends_with_desktop(const char *name) {
    size_t length = text_length(name);
    return length > 8 && strcmp(name + length - 8, ".desktop") == 0;
}
static int make_path(char *path, size_t capacity, const char *directory, const char *name) {
    size_t directory_length = text_length(directory);
    size_t name_length = text_length(name);
    if (directory_length + name_length + 2 > capacity) return -1;
    memcpy(path, directory, directory_length);
    path[directory_length] = '/';
    memcpy(path + directory_length + 1, name, name_length + 1);
    return 0;
}
static int copy_field(char *destination, size_t capacity, const char *source) {
    size_t length = text_length(source);
    if (!capacity || length >= capacity) return -1;
    memcpy(destination, source, length + 1);
    return 0;
}
static int valid_executable(const char *path) {
    if (strncmp(path, "/bin/", 5) != 0) return 0;
    for (size_t i = 0; path[i]; ++i) {
        if (path[i] == '/' && path[i + 1] == '.' && path[i + 2] == '.' && (!path[i + 3] || path[i + 3] == '/')) return 0;
        if (path[i] == '|' || path[i] == ';' || path[i] == '\n' || path[i] == '\r') return 0;
    }
    return access(path, 0) == 0;
}
static int read_launcher(const char *filename, struct lvgl_launcher *launcher) {
    char path[224];
    if (make_path(path, sizeof(path), LVGL_APP_DIRECTORY, filename) != 0) return -1;
    int descriptor = open(path, O_RDONLY);
    if (descriptor < 0) return -1;
    char contents[2048];
    size_t length = 0;
    while (length + 1 < sizeof(contents)) {
        ssize_t amount = read(descriptor, contents + length, sizeof(contents) - length - 1);
        if (amount <= 0) break;
        length += (size_t)amount;
    }
    close(descriptor);
    contents[length] = 0;
    char type[32] = {0};
    char name[64] = {0};
    char executable[LVGL_EXEC_SIZE] = {0};
    int entry_section = 0;
    int hidden = 0;
    size_t position = 0;
    while (position < length) {
        size_t end = position;
        while (end < length && contents[end] != '\n') ++end;
        if (end < sizeof(contents)) contents[end] = 0;
        char *line = trim(contents + position);
        position = end + 1;
        if (!*line || *line == '#') continue;
        if (*line == '[') {
            entry_section = strcmp(line, "[Desktop Entry]") == 0;
            continue;
        }
        if (!entry_section) continue;
        char *separator = strchr(line, '=');
        if (!separator) continue;
        *separator = 0;
        char *key = trim(line);
        char *value = trim(separator + 1);
        if (strcmp(key, "Type") == 0) (void)copy_field(type, sizeof(type), value);
        else if (strcmp(key, "Name") == 0) (void)copy_field(name, sizeof(name), value);
        else if (strcmp(key, "Exec") == 0) (void)copy_field(executable, sizeof(executable), value);
        else if ((strcmp(key, "Hidden") == 0 || strcmp(key, "NoDisplay") == 0) && strcmp(value, "true") == 0) hidden = 1;
    }
    if (hidden || (type[0] && strcmp(type, "Application") != 0) || !name[0] || !valid_executable(executable)) return -1;
    if (copy_field(launcher->name, sizeof(launcher->name), name) != 0 ||
        copy_field(launcher->executable, sizeof(launcher->executable), executable) != 0) return -1;
    return 0;
}
static void load_launchers(void) {
    launcher_count = 0;
    int descriptor = open(LVGL_APP_DIRECTORY, O_RDONLY);
    if (descriptor < 0) return;
    char buffer[1024];
    ssize_t amount;
    while (launcher_count < LVGL_APP_LIMIT && (amount = getdents64(descriptor, buffer, sizeof(buffer))) > 0) {
        size_t position = 0;
        while (position < (size_t)amount && launcher_count < LVGL_APP_LIMIT) {
            struct linux_dirent64 *entry = (struct linux_dirent64 *)(buffer + position);
            if (entry->d_reclen < 19 || position + entry->d_reclen > (size_t)amount) break;
            if (entry->d_type != DT_DIR && ends_with_desktop(entry->d_name)) {
                struct lvgl_launcher launcher;
                if (read_launcher(entry->d_name, &launcher) == 0) launchers[launcher_count++] = launcher;
            }
            position += entry->d_reclen;
        }
    }
    close(descriptor);
}
static size_t append_number(char *output, size_t capacity, size_t used, uint64_t value) {
    char digits[24];
    size_t count = 0;
    do {
        digits[count++] = (char)('0' + value % 10);
        value /= 10;
    } while (value && count < sizeof(digits));
    while (count && used + 1 < capacity) output[used++] = digits[--count];
    output[used] = 0;
    return used;
}
static int split_command(const char *source, char storage[16][LVGL_EXEC_SIZE], char *arguments[17], size_t *count_out) {
    size_t count = 0;
    while (*source) {
        while (*source == ' ' || *source == '\t' || *source == '\r' || *source == '\n') ++source;
        if (!*source) break;
        if (count >= 15) return -1;
        size_t length = 0;
        int quoted = 0;
        int escaped = 0;
        while (*source) {
            char character = *source;
            if (escaped) {
                if (length + 1 >= LVGL_EXEC_SIZE) return -1;
                storage[count][length++] = character;
                escaped = 0;
                ++source;
            } else if (character == '\\') {
                escaped = 1;
                ++source;
            } else if (character == '"') {
                quoted = !quoted;
                ++source;
            } else if (!quoted && (character == ' ' || character == '\t' || character == '\r' || character == '\n')) {
                break;
            } else {
                if (length + 1 >= LVGL_EXEC_SIZE) return -1;
                storage[count][length++] = character;
                ++source;
            }
        }
        if (quoted || escaped || !length) return -1;
        storage[count][length] = 0;
        arguments[count] = storage[count];
        ++count;
    }
    if (!count || !valid_executable(storage[0])) return -1;
    *count_out = count;
    return 0;
}
static struct lvgl_wm_window *window_for_pid(uint64_t pid) {
    for (size_t i = 0; i < LVGL_WINDOW_MAX_WINDOWS; ++i)
        if (windows[i].used && windows[i].pid == pid) return &windows[i];
    return NULL;
}
static int send_message(uint64_t receiver, const struct lvgl_window_message *message) {
    return orion_ipc_send(receiver, message, sizeof(*message)) == (long)sizeof(*message) ? 0 : -1;
}
static void send_reply(uint64_t receiver, uint32_t sequence, int status, uint32_t width, uint32_t height) {
    struct lvgl_window_message response;
    memset(&response, 0, sizeof(response));
    response.magic = LVGL_WINDOW_PROTOCOL_MAGIC;
    response.version = LVGL_WINDOW_PROTOCOL_VERSION;
    response.type = LVGL_WINDOW_MSG_REPLY;
    response.sequence = sequence;
    response.status = status;
    response.width = width;
    response.height = height;
    (void)send_message(receiver, &response);
}
static void send_window_event(struct lvgl_wm_window *window, uint16_t type, uint64_t ticks, uint32_t code, int32_t value, int32_t x, int32_t y, uint32_t buttons) {
    if (!window || !window->used || !window->pid) return;
    struct lvgl_window_message message;
    memset(&message, 0, sizeof(message));
    message.magic = LVGL_WINDOW_PROTOCOL_MAGIC;
    message.version = LVGL_WINDOW_PROTOCOL_VERSION;
    message.type = type;
    message.ticks = ticks;
    message.code = code;
    message.value = value;
    message.x = x;
    message.y = y;
    message.buttons = buttons;
    (void)send_message(window->pid, &message);
}
static int allocate_surface(struct lvgl_wm_window *window, uint32_t width, uint32_t height) {
    uint64_t pixels = (uint64_t)width * height;
    if (!pixels || pixels > (UINT64_MAX - sizeof(struct lvgl_window_surface)) / sizeof(uint16_t)) return -1;
    size_t bytes = sizeof(struct lvgl_window_surface) + (size_t)pixels * sizeof(uint16_t);
    window->handle = shm_create(bytes);
    if (window->handle <= 0) return -1;
    void *mapping = shm_map((orion_shm_handle_t)window->handle);
    if (mapping == MAP_FAILED) {
        (void)shm_close((orion_shm_handle_t)window->handle);
        window->handle = 0;
        return -1;
    }
    window->surface = (struct lvgl_window_surface *)mapping;
    memset(mapping, 0, bytes);
    window->surface->magic = LVGL_WINDOW_SURFACE_MAGIC;
    window->surface->version = LVGL_WINDOW_SURFACE_VERSION;
    window->surface->width = width;
    window->surface->height = height;
    window->surface->stride = width;
    window->max_width = width;
    window->max_height = height;
    return 0;
}
static size_t surface_bytes(const struct lvgl_wm_window *window) {
    return sizeof(struct lvgl_window_surface) + (size_t)window->max_width * window->max_height * sizeof(uint16_t);
}
static void release_surface(struct lvgl_wm_window *window) {
    if (!window) return;
    if (window->surface) {
        (void)munmap(window->surface, surface_bytes(window));
        window->surface = NULL;
    }
    if (window->handle > 0) {
        (void)shm_close((orion_shm_handle_t)window->handle);
        window->handle = 0;
    }
}
static void update_taskbar_layout(void);
static void set_focus_raw(int32_t index);
static void close_menu(int restore_focus);
static void minimize_window(struct lvgl_wm_window *window);
static void restore_window(struct lvgl_wm_window *window);
static void launch_application(size_t index);
static void menu_item_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    uintptr_t action = (uintptr_t)lv_event_get_user_data(event);
    close_menu(0);
    if (action == (uintptr_t)-1) {
        for (size_t i = 0; i < LVGL_WINDOW_MAX_WINDOWS; ++i) {
            if (windows[i].used) {
                set_status("Close all LVGL applications before exiting the desktop.");
                return;
            }
        }
        wm_running = 0;
        return;
    }
    if (action) launch_application((size_t)(action - 1u));
}
static void start_button_event(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        if (menu_open) close_menu(1);
        else {
            menu_open = 1;
            saved_menu_focus = focused_window;
            set_focus_raw(-1);
            lv_obj_remove_flag(menu, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(taskbar);
            lv_obj_move_foreground(menu);
            lvgl_orion_set_keyboard_navigation(1);
            if (start_button) lv_group_focus_obj(start_button);
        }
    }
}
static void screen_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_PRESSED || !menu_open) return;
    lv_obj_t *target = lv_event_get_target(event);
    while (target) {
        if (target == menu || target == start_button) return;
        target = lv_obj_get_parent(target);
    }
    close_menu(1);
}
static void window_task_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    struct lvgl_wm_window *window = (struct lvgl_wm_window *)lv_event_get_user_data(event);
    if (!window || !window->used || !window->created) return;
    close_menu(0);
    if ((int32_t)(window - windows) == focused_window && !window->minimized) minimize_window(window);
    else restore_window(window);
}
static void add_label_style(lv_obj_t *label, uint32_t color) {
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_opa(label, LV_OPA_COVER, 0);
}
static void style_button(lv_obj_t *button, uint32_t color, uint32_t border) {
    lv_obj_set_style_bg_color(button, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(border), 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_radius(button, 0, 0);
    lv_obj_set_style_pad_all(button, 2, 0);
}
static void close_menu(int restore_focus) {
    if (!menu_open) return;
    menu_open = 0;
    if (menu) lv_obj_add_flag(menu, LV_OBJ_FLAG_HIDDEN);
    int32_t next = restore_focus ? saved_menu_focus : -1;
    if (next < 0 || next >= (int32_t)LVGL_WINDOW_MAX_WINDOWS || !windows[next].used || !windows[next].created || windows[next].minimized) next = -1;
    set_focus_raw(next);
}
static void set_focus_raw(int32_t index) {
    if (index >= 0 && index < (int32_t)LVGL_WINDOW_MAX_WINDOWS && windows[index].used && windows[index].created && !windows[index].minimized) {
        focused_window = index;
        lv_obj_move_foreground(windows[index].frame);
    } else focused_window = -1;
    for (size_t i = 0; i < LVGL_WINDOW_MAX_WINDOWS; ++i) {
        struct lvgl_wm_window *window = &windows[i];
        if (window->titlebar) lv_obj_set_style_bg_color(window->titlebar,
            (int32_t)i == focused_window ? lv_color_hex(LVGL_COLOR_TITLE_ACTIVE) : lv_color_hex(LVGL_COLOR_TITLE), 0);
        if (window->task_button) lv_obj_set_style_bg_color(window->task_button,
            (int32_t)i == focused_window ? lv_color_hex(LVGL_COLOR_ACCENT_DARK) : lv_color_hex(0x25313D), 0);
    }
    lvgl_orion_set_keyboard_navigation(focused_window < 0 && !menu_open);
    if (taskbar) lv_obj_move_foreground(taskbar);
    if (menu_open && menu) lv_obj_move_foreground(menu);
}
static void focus_window(struct lvgl_wm_window *window) {
    if (!window) return;
    if (menu_open) {
        menu_open = 0;
        if (menu) lv_obj_add_flag(menu, LV_OBJ_FLAG_HIDDEN);
    }
    set_focus_raw((int32_t)(window - windows));
}
static void minimize_window(struct lvgl_wm_window *window) {
    if (!window || !window->used || !window->created) return;
    window->minimized = 1;
    if (window->frame) lv_obj_add_flag(window->frame, LV_OBJ_FLAG_HIDDEN);
    if ((int32_t)(window - windows) == focused_window) set_focus_raw(-1);
    else set_focus_raw(focused_window);
}
static void restore_window(struct lvgl_wm_window *window) {
    if (!window || !window->used || !window->created) return;
    window->minimized = 0;
    if (window->frame) lv_obj_remove_flag(window->frame, LV_OBJ_FLAG_HIDDEN);
    focus_window(window);
}
static void update_taskbar_layout(void) {
    uint32_t count = 0;
    for (size_t i = 0; i < LVGL_WINDOW_MAX_WINDOWS; ++i)
        if (windows[i].used && windows[i].created && windows[i].task_button) ++count;
    uint32_t gap = 6;
    uint32_t available = screen_width > 112 ? screen_width - 112 : 0;
    uint32_t width = count ? (available > gap * (count - 1) ? (available - gap * (count - 1)) / count : 1) : 1;
    if (width > 126) width = 126;
    uint32_t x = 106;
    uint32_t shown = 0;
    for (size_t i = 0; i < LVGL_WINDOW_MAX_WINDOWS; ++i) {
        struct lvgl_wm_window *window = &windows[i];
        if (!window->task_button) continue;
        if (!window->used || !window->created || x + width > screen_width) {
            lv_obj_add_flag(window->task_button, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(window->task_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(window->task_button, (int32_t)x, 4);
        lv_obj_set_size(window->task_button, (int32_t)width, 24);
        if (window->task_label) lv_obj_set_width(window->task_label, (int32_t)width - 12);
        x += width + gap;
        ++shown;
    }
    (void)shown;
}
static void task_button_create(struct lvgl_wm_window *window) {
    if (!window || window->task_button || !taskbar) return;
    window->task_button = lv_button_create(taskbar);
    if (!window->task_button) return;
    style_button(window->task_button, 0x25313D, LVGL_COLOR_BORDER);
    lv_obj_add_event_cb(window->task_button, window_task_event, LV_EVENT_CLICKED, window);
    if (keyboard_group) lv_group_add_obj(keyboard_group, window->task_button);
    window->task_label = lv_label_create(window->task_button);
    lv_label_set_text(window->task_label, window->title);
    lv_label_set_long_mode(window->task_label, LV_LABEL_LONG_MODE_DOTS);
    add_label_style(window->task_label, LVGL_COLOR_TEXT);
    lv_obj_center(window->task_label);
    update_taskbar_layout();
}
static void pointer_point(lv_event_t *event, lv_point_t *point) {
    lv_indev_t *indev = lv_event_get_indev(event);
    if (!indev) return;
    lv_indev_get_point(indev, point);
}
static void window_titlebar_event(lv_event_t *event) {
    struct lvgl_wm_window *window = (struct lvgl_wm_window *)lv_event_get_user_data(event);
    if (!window || !window->used || !window->created) return;
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        focus_window(window);
        lv_point_t point;
        pointer_point(event, &point);
        window->dragging = 1;
        window->drag_offset_x = point.x - (int32_t)window->x;
        window->drag_offset_y = point.y - (int32_t)window->y;
    } else if (code == LV_EVENT_PRESSING && window->dragging) {
        lv_point_t point;
        pointer_point(event, &point);
        int32_t max_x = screen_width > window->display_width + 2 ? (int32_t)(screen_width - window->display_width - 2) : 0;
        uint32_t work_height = screen_height > LVGL_TASKBAR_HEIGHT ? screen_height - LVGL_TASKBAR_HEIGHT : 0;
        int32_t max_y = work_height > window->display_height + LVGL_TITLEBAR_HEIGHT + 2 ?
                        (int32_t)(work_height - window->display_height - LVGL_TITLEBAR_HEIGHT - 2) : 0;
        int32_t x = point.x - window->drag_offset_x;
        int32_t y = point.y - window->drag_offset_y;
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        if (x > max_x) x = max_x;
        if (y > max_y) y = max_y;
        window->x = (uint32_t)x;
        window->y = (uint32_t)y;
        lv_obj_set_pos(window->frame, x, y);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) window->dragging = 0;
}
static void send_pointer_event(struct lvgl_wm_window *window, lv_event_t *event, uint32_t buttons) {
    if (!window || !window->created || window->minimized || window->closing) return;
    lv_point_t point;
    pointer_point(event, &point);
    lv_area_t coords;
    lv_obj_get_coords(window->content, &coords);
    int32_t local_x = point.x - coords.x1;
    int32_t local_y = point.y - coords.y1;
    if (local_x < 0) local_x = 0;
    if (local_y < 0) local_y = 0;
    if (local_x >= (int32_t)window->display_width) local_x = (int32_t)window->display_width - 1;
    if (local_y >= (int32_t)window->display_height) local_y = (int32_t)window->display_height - 1;
    int32_t app_x = (int32_t)((int64_t)local_x * window->app_width / window->display_width);
    int32_t app_y = (int32_t)((int64_t)local_y * window->app_height / window->display_height);
    send_window_event(window, LVGL_WINDOW_MSG_EVENT_POINTER, getticks(), 0, 0, app_x, app_y, buttons);
}
static void window_content_event(lv_event_t *event) {
    struct lvgl_wm_window *window = (struct lvgl_wm_window *)lv_event_get_user_data(event);
    if (!window || !window->used || !window->created) return;
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        focus_window(window);
        send_pointer_event(window, event, 1);
    } else if (code == LV_EVENT_PRESSING) send_pointer_event(window, event, 1);
    else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) send_pointer_event(window, event, 0);
}
static void close_button_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    struct lvgl_wm_window *window = (struct lvgl_wm_window *)lv_event_get_user_data(event);
    if (!window || !window->used || !window->created || window->closing) return;
    focus_window(window);
    window->closing = 1;
    send_window_event(window, LVGL_WINDOW_MSG_EVENT_CLOSE, getticks(), 0, 0, 0, 0, 0);
}
static void minimize_button_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    struct lvgl_wm_window *window = (struct lvgl_wm_window *)lv_event_get_user_data(event);
    if (window) minimize_window(window);
}
static void update_window_geometry(struct lvgl_wm_window *window) {
    if (!window || !window->frame) return;
    lv_obj_set_pos(window->frame, (int32_t)window->x, (int32_t)window->y);
    lv_obj_set_size(window->frame, (int32_t)window->display_width + 2,
                    (int32_t)window->display_height + LVGL_TITLEBAR_HEIGHT + 2);
    lv_obj_set_size(window->titlebar, (int32_t)window->display_width, LVGL_TITLEBAR_HEIGHT);
    lv_obj_set_size(window->content, (int32_t)window->display_width, (int32_t)window->display_height);
    lv_obj_set_size(window->image, (int32_t)window->display_width, (int32_t)window->display_height);
    lv_obj_set_pos(window->minimize_button, (int32_t)window->display_width - 42, 3);
    lv_obj_set_pos(window->close_button, (int32_t)window->display_width - 21, 3);
    lv_obj_set_width(window->title_label, (int32_t)window->display_width - 68);
    lv_obj_set_pos(window->resize_handle, (int32_t)window->display_width - LVGL_RESIZE_HANDLE_SIZE - 1,
                    (int32_t)window->display_height + LVGL_TITLEBAR_HEIGHT - LVGL_RESIZE_HANDLE_SIZE + 1);
    lv_obj_invalidate(window->image);
}
static void window_resize_event(lv_event_t *event) {
    struct lvgl_wm_window *window = (struct lvgl_wm_window *)lv_event_get_user_data(event);
    if (!window || !window->used || !window->created) return;
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        focus_window(window);
        lv_point_t point;
        pointer_point(event, &point);
        window->resizing = 1;
        window->resize_start_x = point.x;
        window->resize_start_y = point.y;
        window->resize_start_width = window->display_width;
        window->resize_start_height = window->display_height;
    } else if (code == LV_EVENT_PRESSING && window->resizing) {
        lv_point_t point;
        pointer_point(event, &point);
        int64_t width = (int64_t)window->resize_start_width + point.x - window->resize_start_x;
        int64_t height = (int64_t)window->resize_start_height + point.y - window->resize_start_y;
        if (width < 120) width = 120;
        if (height < 72) height = 72;
        int64_t max_width = screen_width > window->x + 2 ? screen_width - window->x - 2 : 120;
        uint32_t work_height = screen_height > LVGL_TASKBAR_HEIGHT ? screen_height - LVGL_TASKBAR_HEIGHT : 0;
        int64_t max_height = work_height > window->y + LVGL_TITLEBAR_HEIGHT + 2 ?
                             work_height - window->y - LVGL_TITLEBAR_HEIGHT - 2 : 72;
        if (width > max_width) width = max_width;
        if (height > max_height) height = max_height;
        window->display_width = (uint32_t)width;
        window->display_height = (uint32_t)height;
        update_window_geometry(window);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) window->resizing = 0;
}
static void create_window_objects(struct lvgl_wm_window *window) {
    window->frame = lv_obj_create(desktop_screen);
    if (!window->frame) return;
    lv_obj_remove_flag(window->frame, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(window->frame, lv_color_hex(LVGL_COLOR_BORDER), 0);
    lv_obj_set_style_bg_opa(window->frame, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(window->frame, 0, 0);
    lv_obj_set_style_radius(window->frame, 0, 0);
    lv_obj_set_style_pad_all(window->frame, 1, 0);
    window->titlebar = lv_obj_create(window->frame);
    lv_obj_remove_flag(window->titlebar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(window->titlebar, 1, 1);
    lv_obj_set_size(window->titlebar, (int32_t)window->display_width, LVGL_TITLEBAR_HEIGHT);
    lv_obj_set_style_bg_color(window->titlebar, lv_color_hex(LVGL_COLOR_TITLE_ACTIVE), 0);
    lv_obj_set_style_bg_opa(window->titlebar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(window->titlebar, 0, 0);
    lv_obj_set_style_radius(window->titlebar, 0, 0);
    lv_obj_set_style_pad_all(window->titlebar, 0, 0);
    lv_obj_add_flag(window->titlebar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(window->titlebar, window_titlebar_event, LV_EVENT_ALL, window);
    window->title_label = lv_label_create(window->titlebar);
    lv_label_set_text(window->title_label, window->title);
    lv_label_set_long_mode(window->title_label, LV_LABEL_LONG_MODE_DOTS);
    add_label_style(window->title_label, LVGL_COLOR_TEXT);
    lv_obj_set_pos(window->title_label, 8, 4);
    lv_obj_set_width(window->title_label, (int32_t)window->display_width - 68);
    window->minimize_button = lv_button_create(window->titlebar);
    style_button(window->minimize_button, 0x30485A, LVGL_COLOR_BORDER);
    lv_obj_set_pos(window->minimize_button, (int32_t)window->display_width - 42, 3);
    lv_obj_set_size(window->minimize_button, 18, 18);
    lv_obj_add_event_cb(window->minimize_button, minimize_button_event, LV_EVENT_CLICKED, window);
    lv_obj_t *min_label = lv_label_create(window->minimize_button);
    lv_label_set_text(min_label, "-");
    add_label_style(min_label, LVGL_COLOR_TEXT);
    lv_obj_center(min_label);
    window->close_button = lv_button_create(window->titlebar);
    style_button(window->close_button, LVGL_COLOR_RED, LVGL_COLOR_BORDER);
    lv_obj_set_pos(window->close_button, (int32_t)window->display_width - 21, 3);
    lv_obj_set_size(window->close_button, 18, 18);
    lv_obj_add_event_cb(window->close_button, close_button_event, LV_EVENT_CLICKED, window);
    lv_obj_t *close_label = lv_label_create(window->close_button);
    lv_label_set_text(close_label, "x");
    add_label_style(close_label, LVGL_COLOR_TEXT);
    lv_obj_center(close_label);
    window->content = lv_obj_create(window->frame);
    lv_obj_remove_flag(window->content, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(window->content, 1, LVGL_TITLEBAR_HEIGHT + 1);
    lv_obj_set_size(window->content, (int32_t)window->display_width, (int32_t)window->display_height);
    lv_obj_set_style_bg_color(window->content, lv_color_hex(LVGL_COLOR_WINDOW), 0);
    lv_obj_set_style_bg_opa(window->content, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(window->content, 0, 0);
    lv_obj_set_style_radius(window->content, 0, 0);
    lv_obj_set_style_pad_all(window->content, 0, 0);
    lv_obj_add_flag(window->content, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(window->content, window_content_event, LV_EVENT_ALL, window);
    window->image = lv_image_create(window->content);
    lv_obj_remove_flag(window->image, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    memset(&window->image_descriptor, 0, sizeof(window->image_descriptor));
    window->image_descriptor.header.magic = LV_IMAGE_HEADER_MAGIC;
    window->image_descriptor.header.cf = LV_COLOR_FORMAT_RGB565;
    window->image_descriptor.header.w = window->app_width;
    window->image_descriptor.header.h = window->app_height;
    window->image_descriptor.header.stride = window->surface->stride * sizeof(uint16_t);
    window->image_descriptor.data_size = window->max_width * window->max_height * sizeof(uint16_t);
    window->image_descriptor.data = (const uint8_t *)window->surface->pixels;
    lv_image_set_src(window->image, &window->image_descriptor);
    lv_image_set_inner_align(window->image, LV_IMAGE_ALIGN_STRETCH);
    lv_obj_set_pos(window->image, 0, 0);
    lv_obj_set_size(window->image, (int32_t)window->display_width, (int32_t)window->display_height);
    window->resize_handle = lv_obj_create(window->frame);
    lv_obj_remove_flag(window->resize_handle, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(window->resize_handle, LVGL_RESIZE_HANDLE_SIZE, LVGL_RESIZE_HANDLE_SIZE);
    lv_obj_set_pos(window->resize_handle, (int32_t)window->display_width - LVGL_RESIZE_HANDLE_SIZE - 1,
                    (int32_t)window->display_height + LVGL_TITLEBAR_HEIGHT - LVGL_RESIZE_HANDLE_SIZE + 1);
    lv_obj_set_style_bg_color(window->resize_handle, lv_color_hex(LVGL_COLOR_ACCENT), 0);
    lv_obj_set_style_bg_opa(window->resize_handle, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(window->resize_handle, lv_color_hex(LVGL_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(window->resize_handle, 1, 0);
    lv_obj_set_style_radius(window->resize_handle, 0, 0);
    lv_obj_set_style_pad_all(window->resize_handle, 0, 0);
    lv_obj_add_flag(window->resize_handle, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(window->resize_handle, window_resize_event, LV_EVENT_ALL, window);
    if (!window->titlebar || !window->title_label || !window->content || !window->image ||
        !window->close_button || !window->minimize_button || !window->resize_handle) {
        lv_obj_delete(window->frame);
        window->frame = NULL;
        return;
    }
    task_button_create(window);
    update_window_geometry(window);
}
static void launch_application(size_t index) {
    if (index >= launcher_count) return;
    size_t slot = LVGL_WINDOW_MAX_WINDOWS;
    for (size_t i = 0; i < LVGL_WINDOW_MAX_WINDOWS; ++i)
        if (!windows[i].used) { slot = i; break; }
    if (slot == LVGL_WINDOW_MAX_WINDOWS) {
        set_status("The LVGL desktop window limit has been reached.");
        return;
    }
    uint32_t max_width = screen_width > 32 ? screen_width - 16 : screen_width;
    uint32_t max_height = screen_height > LVGL_TASKBAR_HEIGHT + LVGL_TITLEBAR_HEIGHT + 32 ?
                          screen_height - LVGL_TASKBAR_HEIGHT - LVGL_TITLEBAR_HEIGHT - 16 : 64;
    if (max_width > LVGL_WINDOW_MAX_WIDTH) max_width = LVGL_WINDOW_MAX_WIDTH;
    if (max_height > LVGL_WINDOW_MAX_HEIGHT) max_height = LVGL_WINDOW_MAX_HEIGHT;
    if (max_width < 120 || max_height < 72) {
        set_status("The screen is too small for an LVGL application window.");
        return;
    }
    struct lvgl_wm_window *window = &windows[slot];
    memset(window, 0, sizeof(*window));
    if (allocate_surface(window, max_width, max_height) != 0) {
        memset(window, 0, sizeof(*window));
        set_status("Could not allocate an LVGL application surface.");
        return;
    }
    char storage[16][LVGL_EXEC_SIZE];
    char *arguments[17];
    size_t argument_count = 0;
    if (split_command(launchers[index].executable, storage, arguments, &argument_count) != 0) {
        release_surface(window);
        memset(window, 0, sizeof(*window));
        set_status("The selected LVGL application command is invalid.");
        return;
    }
    char marker[80];
    size_t used = 0;
    marker[0] = 0;
    const char *prefix = "--lvgl-window=";
    while (*prefix && used + 1 < sizeof(marker)) marker[used++] = *prefix++;
    marker[used] = 0;
    used = append_number(marker, sizeof(marker), used, (uint64_t)getpid());
    if (used + 1 < sizeof(marker)) marker[used++] = ',';
    marker[used] = 0;
    used = append_number(marker, sizeof(marker), used, (uint64_t)window->handle);
    if (used + 1 < sizeof(marker)) marker[used++] = ',';
    marker[used] = 0;
    used = append_number(marker, sizeof(marker), used, max_width);
    if (used + 1 < sizeof(marker)) marker[used++] = ',';
    marker[used] = 0;
    (void)append_number(marker, sizeof(marker), used, max_height);
    arguments[argument_count++] = marker;
    arguments[argument_count] = NULL;
    pid_t child = fork();
    if (child < 0) {
        release_surface(window);
        memset(window, 0, sizeof(*window));
        set_status("Could not start the selected LVGL application.");
        return;
    }
    if (child == 0) {
        execve(arguments[0], arguments, NULL);
        puts("lvgl-session: cannot start LVGL application");
        exit(127);
    }
    window->pid = (uint64_t)child;
    window->used = 1;
    copy_text(window->title, sizeof(window->title), launchers[index].name);
    menu_open = 0;
    if (menu) lv_obj_add_flag(menu, LV_OBJ_FLAG_HIDDEN);
    set_focus_raw(-1);
    set_status("Starting LVGL application...");
}
static void create_window(struct lvgl_wm_window *window, const struct lvgl_window_message *message) {
    if (!message->width || !message->height || message->width < 120 || message->height < 72 ||
        message->width > window->max_width || message->height > window->max_height) {
        send_reply(window->pid, message->sequence, -1, 0, 0);
        return;
    }
    window->app_width = message->width;
    window->app_height = message->height;
    window->display_width = message->width;
    window->display_height = message->height;
    window->surface->window_width = message->width;
    window->surface->window_height = message->height;
    if (message->text[0]) copy_text(window->title, sizeof(window->title), message->text);
    uint32_t available_width = screen_width > window->display_width + 2 ? screen_width - window->display_width - 2 : 0;
    uint32_t available_height = screen_height > LVGL_TASKBAR_HEIGHT + window->display_height + LVGL_TITLEBAR_HEIGHT + 2 ?
                                screen_height - LVGL_TASKBAR_HEIGHT - window->display_height - LVGL_TITLEBAR_HEIGHT - 2 : 0;
    window->x = available_width ? (uint32_t)(24 + (window->pid * 29) % (available_width + 1)) : 0;
    window->y = available_height ? (uint32_t)(24 + (window->pid * 17) % (available_height + 1)) : 0;
    if (window->x > available_width) window->x = available_width;
    if (window->y > available_height) window->y = available_height;
    window->created = 1;
    if (!window->title[0]) copy_text(window->title, sizeof(window->title), "LVGL Application");
    create_window_objects(window);
    if (!window->frame) {
        window->created = 0;
        send_reply(window->pid, message->sequence, -1, 0, 0);
        return;
    }
    if (window->task_label) lv_label_set_text(window->task_label, window->title);
    focus_window(window);
    set_status("LVGL application is running in a window.");
    update_taskbar_layout();
    send_reply(window->pid, message->sequence, 0, window->app_width, window->app_height);
}
static int dispatch_message(uint64_t sender, const struct lvgl_window_message *message) {
    if (!message || message->magic != LVGL_WINDOW_PROTOCOL_MAGIC ||
        message->version != LVGL_WINDOW_PROTOCOL_VERSION) return 0;
    struct lvgl_wm_window *window = window_for_pid(sender);
    if (!window) return 0;
    if (message->type == LVGL_WINDOW_MSG_CREATE) {
        if (window->created) send_reply(sender, message->sequence, -1, 0, 0);
        else create_window(window, message);
        return 1;
    }
    if (!window->created) {
        send_reply(sender, message->sequence, -1, 0, 0);
        return 1;
    }
    if (message->type == LVGL_WINDOW_MSG_PRESENT) {
        if (window->present_pending || window->surface->magic != LVGL_WINDOW_SURFACE_MAGIC ||
            window->surface->window_width != window->app_width || window->surface->window_height != window->app_height) {
            send_reply(sender, message->sequence, -1, 0, 0);
            return 1;
        }
        window->pending_sequence = message->sequence;
        window->present_pending = 1;
        lv_obj_invalidate(window->image);
        if (window->minimized) {
            send_reply(sender, message->sequence, 0, window->app_width, window->app_height);
            window->present_pending = 0;
            window->pending_sequence = 0;
        }
    } else if (message->type == LVGL_WINDOW_MSG_MINIMIZE) {
        minimize_window(window);
        send_reply(sender, message->sequence, 0, 0, 0);
    } else if (message->type == LVGL_WINDOW_MSG_RESTORE) {
        restore_window(window);
        send_reply(sender, message->sequence, 0, window->app_width, window->app_height);
    } else if (message->type == LVGL_WINDOW_MSG_CLOSE) {
        window->closing = 1;
        send_reply(sender, message->sequence, 0, 0, 0);
    } else send_reply(sender, message->sequence, -1, 0, 0);
    return 1;
}
static void poll_ipc(void) {
    struct lvgl_window_message message;
    uint64_t sender = 0;
    long amount;
    while ((amount = orion_ipc_try_receive(0, &message, sizeof(message), &sender)) > 0)
        if (amount == (long)sizeof(message)) (void)dispatch_message(sender, &message);
}
static void complete_present_replies(void) {
    for (size_t i = 0; i < LVGL_WINDOW_MAX_WINDOWS; ++i) {
        struct lvgl_wm_window *window = &windows[i];
        if (!window->used || !window->present_pending) continue;
        send_reply(window->pid, window->pending_sequence, 0, window->app_width, window->app_height);
        window->present_pending = 0;
        window->pending_sequence = 0;
    }
}
static void key_event(uint16_t code, int32_t value, uint64_t ticks) {
    if (focused_window < 0 || focused_window >= (int32_t)LVGL_WINDOW_MAX_WINDOWS) return;
    struct lvgl_wm_window *window = &windows[focused_window];
    if (!window->used || !window->created || window->minimized || window->closing) return;
    send_window_event(window, LVGL_WINDOW_MSG_EVENT_KEY, ticks, code, value, 0, 0, 0);
}
static int reap_children(void) {
    int changed = 0;
    for (size_t i = 0; i < LVGL_WINDOW_MAX_WINDOWS; ++i) {
        struct lvgl_wm_window *window = &windows[i];
        if (!window->used || !window->pid) continue;
        int status = 0;
        pid_t result = wait4((pid_t)window->pid, &status, WNOHANG, NULL);
        if (result != (pid_t)window->pid) continue;
        if (window->frame) lv_obj_delete(window->frame);
        if (window->task_button) lv_obj_delete(window->task_button);
        release_surface(window);
        if (focused_window == (int32_t)i) focused_window = -1;
        memset(window, 0, sizeof(*window));
        changed = 1;
    }
    if (changed) {
        update_taskbar_layout();
        int32_t next = -1;
        for (size_t i = 0; i < LVGL_WINDOW_MAX_WINDOWS; ++i)
            if (windows[i].used && windows[i].created && !windows[i].minimized) next = (int32_t)i;
        set_focus_raw(next);
        set_status("LVGL application closed.");
    }
    return changed;
}
static void menu_create(void) {
    menu = lv_obj_create(desktop_screen);
    lv_obj_remove_flag(menu, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(menu, lv_color_hex(LVGL_COLOR_PANEL), 0);
    lv_obj_set_style_bg_opa(menu, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(menu, lv_color_hex(LVGL_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(menu, 1, 0);
    lv_obj_set_style_radius(menu, 0, 0);
    lv_obj_set_style_pad_all(menu, 6, 0);
    lv_obj_add_flag(menu, LV_OBJ_FLAG_HIDDEN);
    uint32_t item_count = (uint32_t)launcher_count + 1;
    uint32_t menu_height = 44 + item_count * LVGL_MENU_ROW_HEIGHT;
    uint32_t max_height = screen_height > LVGL_TASKBAR_HEIGHT + 8 ? screen_height - LVGL_TASKBAR_HEIGHT - 8 : 64;
    if (menu_height > max_height) menu_height = max_height;
    if (menu_height < 44) menu_height = 44;
    lv_obj_set_size(menu, LVGL_MENU_WIDTH, (int32_t)menu_height);
    lv_obj_set_pos(menu, 8, (int32_t)(screen_height - LVGL_TASKBAR_HEIGHT - menu_height));
    lv_obj_set_scroll_dir(menu, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(menu, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_t *heading = lv_label_create(menu);
    lv_label_set_text(heading, "LVGL Applications");
    add_label_style(heading, LVGL_COLOR_TEXT);
    lv_obj_set_pos(heading, 8, 6);
    if (!launcher_count) {
        lv_obj_t *empty = lv_label_create(menu);
        lv_label_set_text(empty, "No LVGL applications installed");
        add_label_style(empty, LVGL_COLOR_MUTED);
        lv_obj_set_pos(empty, 8, 34);
    }
    for (size_t i = 0; i < launcher_count; ++i) {
        lv_obj_t *button = lv_button_create(menu);
        style_button(button, 0x1E2A35, LVGL_COLOR_BORDER);
        lv_obj_set_pos(button, 2, 34 + (int32_t)i * LVGL_MENU_ROW_HEIGHT);
        lv_obj_set_size(button, LVGL_MENU_WIDTH - 16, LVGL_MENU_ROW_HEIGHT - 2);
        lv_obj_add_event_cb(button, menu_item_event, LV_EVENT_CLICKED, (void *)(uintptr_t)(i + 1));
        if (keyboard_group) lv_group_add_obj(keyboard_group, button);
        lv_obj_t *label = lv_label_create(button);
        lv_label_set_text(label, launchers[i].name);
        lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
        add_label_style(label, LVGL_COLOR_TEXT);
        lv_obj_set_width(label, LVGL_MENU_WIDTH - 36);
        lv_obj_center(label);
    }
    lv_obj_t *exit_button = lv_button_create(menu);
    style_button(exit_button, 0x25313D, LVGL_COLOR_BORDER);
    lv_obj_set_pos(exit_button, 2, 34 + (int32_t)launcher_count * LVGL_MENU_ROW_HEIGHT);
    lv_obj_set_size(exit_button, LVGL_MENU_WIDTH - 16, LVGL_MENU_ROW_HEIGHT - 2);
    lv_obj_add_event_cb(exit_button, menu_item_event, LV_EVENT_CLICKED, (void *)(uintptr_t)-1);
    if (keyboard_group) lv_group_add_obj(keyboard_group, exit_button);
    lv_obj_t *exit_label = lv_label_create(exit_button);
    lv_label_set_text(exit_label, "Exit LVGL Desktop");
    add_label_style(exit_label, LVGL_COLOR_TEXT);
    lv_obj_center(exit_label);
}
static void create_shell(void) {
    desktop_screen = lv_screen_active();
    if (!desktop_screen) return;
    lv_obj_clean(desktop_screen);
    lv_obj_set_style_bg_color(desktop_screen, lv_color_hex(LVGL_COLOR_DESKTOP), 0);
    lv_obj_set_style_bg_opa(desktop_screen, LV_OPA_COVER, 0);
    lv_obj_add_flag(desktop_screen, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(desktop_screen, screen_event, LV_EVENT_ALL, NULL);
    screen_width = (uint32_t)lv_display_get_horizontal_resolution(lvgl_orion_get_display());
    screen_height = (uint32_t)lv_display_get_vertical_resolution(lvgl_orion_get_display());
    desktop_title = lv_label_create(desktop_screen);
    lv_label_set_text(desktop_title, "OrionOS | LVGL-Kit Desktop");
    add_label_style(desktop_title, LVGL_COLOR_TEXT);
    lv_obj_set_pos(desktop_title, 24, 22);
    lv_obj_t *subtitle = lv_label_create(desktop_screen);
    lv_label_set_text(subtitle, "LVGL application workspace");
    add_label_style(subtitle, LVGL_COLOR_MUTED);
    lv_obj_set_pos(subtitle, 24, 48);
    status_label = lv_label_create(desktop_screen);
    lv_label_set_text(status_label, "Open Start to launch an LVGL application.");
    add_label_style(status_label, LVGL_COLOR_MUTED);
    lv_obj_set_pos(status_label, 24, 76);
    taskbar = lv_obj_create(desktop_screen);
    lv_obj_remove_flag(taskbar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(taskbar, 0, (int32_t)screen_height - LVGL_TASKBAR_HEIGHT);
    lv_obj_set_size(taskbar, (int32_t)screen_width, LVGL_TASKBAR_HEIGHT);
    lv_obj_set_style_bg_color(taskbar, lv_color_hex(LVGL_COLOR_PANEL), 0);
    lv_obj_set_style_bg_opa(taskbar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(taskbar, 0, 0);
    lv_obj_set_style_radius(taskbar, 0, 0);
    lv_obj_set_style_pad_all(taskbar, 0, 0);
    lv_obj_t *taskbar_edge = lv_obj_create(taskbar);
    lv_obj_remove_flag(taskbar_edge, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(taskbar_edge, 0, 0);
    lv_obj_set_size(taskbar_edge, (int32_t)screen_width, 1);
    lv_obj_set_style_bg_color(taskbar_edge, lv_color_hex(LVGL_COLOR_PANEL_EDGE), 0);
    lv_obj_set_style_bg_opa(taskbar_edge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(taskbar_edge, 0, 0);
    lv_obj_set_style_pad_all(taskbar_edge, 0, 0);
    start_button = lv_button_create(taskbar);
    style_button(start_button, 0x25313D, LVGL_COLOR_BORDER);
    lv_obj_set_pos(start_button, 8, 4);
    lv_obj_set_size(start_button, 88, 24);
    lv_obj_add_event_cb(start_button, start_button_event, LV_EVENT_CLICKED, NULL);
    if (keyboard_group) lv_group_add_obj(keyboard_group, start_button);
    start_label = lv_label_create(start_button);
    lv_label_set_text(start_label, "Start");
    add_label_style(start_label, LVGL_COLOR_TEXT);
    lv_obj_center(start_label);
    menu_create();
    pointer_cursor = lv_obj_create(desktop_screen);
    lv_obj_remove_flag(pointer_cursor, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(pointer_cursor, 10, 14);
    lv_obj_set_style_bg_color(pointer_cursor, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(pointer_cursor, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(pointer_cursor, lv_color_hex(LVGL_COLOR_ACCENT), 0);
    lv_obj_set_style_border_width(pointer_cursor, 1, 0);
    lv_obj_set_style_radius(pointer_cursor, 0, 0);
    lv_obj_set_style_pad_all(pointer_cursor, 0, 0);
    lvgl_orion_set_pointer_cursor(pointer_cursor);
    lvgl_orion_set_keyboard_navigation(1);
    if (keyboard_group && start_button) lv_group_focus_obj(start_button);
}
int lvgl_wm_run(void) {
    load_launchers();
    keyboard_group = lvgl_orion_get_keyboard_group();
    create_shell();
    if (!desktop_screen || !taskbar || !menu) return 1;
    lvgl_orion_set_key_callback(key_event);
    wm_running = 1;
    while (wm_running) {
        poll_ipc();
        (void)reap_children();
        lvgl_orion_step();
        complete_present_replies();
        sched_yield();
    }
    lvgl_orion_set_key_callback(NULL);
    for (size_t i = 0; i < LVGL_WINDOW_MAX_WINDOWS; ++i) {
        if (windows[i].frame) lv_obj_delete(windows[i].frame);
        if (windows[i].task_button) lv_obj_delete(windows[i].task_button);
        release_surface(&windows[i]);
        memset(&windows[i], 0, sizeof(windows[i]));
    }
    if (pointer_cursor) lvgl_orion_set_pointer_cursor(NULL);
    return 0;
}
