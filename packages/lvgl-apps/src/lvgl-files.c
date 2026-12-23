#include "lvgl_window.h"
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/dirent.h>
#include <unistd.h>
#define PATH_CAPACITY 256
#define ENTRY_CAPACITY 24
#define ENTRY_NAME_CAPACITY 128
#define FILE_PREVIEW_CAPACITY 4096
#define COLOR_BACKGROUND 0x131E29u
#define COLOR_PANEL 0x19232Eu
#define COLOR_TEXT 0xEAF0F5u
#define COLOR_MUTED 0x9EADBAu
#define COLOR_ACCENT 0x499ADBu
struct file_entry {
    char name[ENTRY_NAME_CAPACITY];
    uint8_t directory;
    lv_obj_t *button;
    lv_obj_t *label;
    lv_obj_t *name_label;
};
static struct file_entry entries[ENTRY_CAPACITY];
static lv_obj_t *path_input;
static lv_obj_t *preview_panel;
static lv_obj_t *preview_label;
static lv_obj_t *list_panel;
static lv_obj_t *status_label;
static lv_group_t *keyboard_group;
static size_t entry_count;
static size_t text_length(const char *text) {
    size_t length = 0;
    while (text && text[length]) ++length;
    return length;
}
static void copy_text(char *destination, size_t capacity, const char *source) {
    size_t index = 0;
    if (!capacity) return;
    while (source && source[index] && index + 1 < capacity) {
        destination[index] = source[index];
        ++index;
    }
    destination[index] = 0;
}
static int build_path(char *destination, size_t capacity, const char *base, const char *name) {
    size_t base_length = text_length(base);
    size_t name_length = text_length(name);
    int separator = base_length && base[base_length - 1] != '/';
    if (base_length + (size_t)separator + name_length + 1 > capacity) return -1;
    memcpy(destination, base, base_length);
    if (separator) destination[base_length++] = '/';
    memcpy(destination + base_length, name, name_length + 1);
    return 0;
}
static void show_preview(const char *text) {
    lv_label_set_text(preview_label, text ? text : "");
    lv_obj_scroll_to_y(preview_panel, 32767, LV_ANIM_OFF);
}
static void preview_file(const char *name) {
    char path[PATH_CAPACITY + ENTRY_NAME_CAPACITY];
    if (build_path(path, sizeof(path), lv_textarea_get_text(path_input), name) != 0) {
        show_preview("Path is too long.");
        return;
    }
    int descriptor = open(path, O_RDONLY);
    if (descriptor < 0) {
        show_preview("Cannot open this file.");
        return;
    }
    static char contents[FILE_PREVIEW_CAPACITY];
    size_t used = 0;
    int binary = 0;
    while (used + 1 < sizeof(contents)) {
        ssize_t amount = read(descriptor, contents + used, sizeof(contents) - used - 1);
        if (amount <= 0) break;
        for (ssize_t i = 0; i < amount; ++i) if (contents[used + (size_t)i] == 0) binary = 1;
        used += (size_t)amount;
    }
    close(descriptor);
    if (binary) {
        show_preview("Binary file preview is unavailable.");
        return;
    }
    contents[used] = 0;
    if (!used) copy_text(contents, sizeof(contents), "Empty file.");
    show_preview(contents);
}
static void load_directory(const char *path) {
    lv_textarea_set_text(path_input, path);
    for (size_t i = 0; i < ENTRY_CAPACITY; ++i) lv_obj_add_flag(entries[i].button, LV_OBJ_FLAG_HIDDEN);
    entry_count = 0;
    int descriptor = open(path, O_RDONLY);
    if (descriptor < 0) {
        lv_label_set_text(status_label, "Cannot open directory.");
        show_preview("");
        return;
    }
    char buffer[1024];
    ssize_t amount;
    while (entry_count < ENTRY_CAPACITY && (amount = getdents64(descriptor, buffer, sizeof(buffer))) > 0) {
        size_t position = 0;
        while (position < (size_t)amount && entry_count < ENTRY_CAPACITY) {
            struct linux_dirent64 *entry = (struct linux_dirent64 *)(buffer + position);
            if (entry->d_reclen < 19 || position + entry->d_reclen > (size_t)amount) break;
            if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, "..")) {
                struct file_entry *item = &entries[entry_count];
                copy_text(item->name, sizeof(item->name), entry->d_name);
                item->directory = entry->d_type == DT_DIR;
                lv_label_set_text(item->label, item->directory ? "[DIR]" : "[FILE]");
                lv_label_set_text(item->name_label, item->name);
                lv_obj_remove_flag(item->button, LV_OBJ_FLAG_HIDDEN);
                lv_obj_set_pos(item->button, 5, (int32_t)(entry_count * 26));
                lv_obj_set_pos(item->label, 4, 3);
                lv_obj_set_pos(item->name_label, 54, 3);
                ++entry_count;
            }
            position += entry->d_reclen;
        }
    }
    close(descriptor);
    if (amount < 0) lv_label_set_text(status_label, "Directory read failed.");
    else if (entry_count == ENTRY_CAPACITY) lv_label_set_text(status_label, "Showing the first 24 entries.");
    else lv_label_set_text(status_label, "Directory loaded.");
    show_preview("Select a file to preview its text, or select a folder to open it.");
}
static void entry_clicked(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    struct file_entry *item = (struct file_entry *)lv_event_get_user_data(event);
    if (!item) return;
    if (item->directory) {
        char path[PATH_CAPACITY + ENTRY_NAME_CAPACITY];
        if (build_path(path, sizeof(path), lv_textarea_get_text(path_input), item->name) != 0) {
            lv_label_set_text(status_label, "Path is too long.");
            return;
        }
        load_directory(path);
    } else {
        preview_file(item->name);
    }
}
static void go_clicked(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) load_directory(lv_textarea_get_text(path_input));
}
static void up_clicked(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    char path[PATH_CAPACITY];
    copy_text(path, sizeof(path), lv_textarea_get_text(path_input));
    size_t length = text_length(path);
    while (length > 1 && path[length - 1] == '/') path[--length] = 0;
    while (length > 1 && path[length - 1] != '/') path[--length] = 0;
    if (length > 1) path[length - 1] = 0;
    if (!length) copy_text(path, sizeof(path), "/");
    load_directory(path);
}
static void path_ready(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_READY) load_directory(lv_textarea_get_text(path_input));
}
static lv_obj_t *create_button(lv_obj_t *parent, const char *text, int32_t x, int32_t y, int32_t width, int32_t height, lv_event_cb_t callback, void *user_data) {
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, width, height);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, user_data);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    if (keyboard_group) lv_group_add_obj(keyboard_group, button);
    return button;
}
int main(int argc, char **argv) {
    struct lvgl_window window;
    if (lvgl_window_open(&window, argc, argv, "LVGL File Manager", 620, 420) != 0) {
        puts("lvgl-files: cannot connect to the LVGL desktop");
        return 1;
    }
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    keyboard_group = lvgl_window_get_keyboard_group(&window);
    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "File Manager");
    lv_obj_set_style_text_color(title, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_pos(title, 12, 7);
    path_input = lv_textarea_create(screen);
    lv_obj_set_pos(path_input, 12, 33);
    lv_obj_set_size(path_input, 382, 34);
    lv_textarea_set_one_line(path_input, true);
    lv_textarea_set_max_length(path_input, PATH_CAPACITY - 1);
    lv_textarea_set_placeholder_text(path_input, "Directory path");
    lv_obj_add_event_cb(path_input, path_ready, LV_EVENT_READY, NULL);
    if (keyboard_group) lv_group_add_obj(keyboard_group, path_input);
    create_button(screen, "Up", 402, 33, 76, 34, up_clicked, NULL);
    create_button(screen, "Open", 484, 33, 124, 34, go_clicked, NULL);
    status_label = lv_label_create(screen);
    lv_label_set_text(status_label, "Select a file or folder.");
    lv_obj_set_style_text_color(status_label, lv_color_hex(COLOR_MUTED), 0);
    lv_obj_set_pos(status_label, 12, 71);
    list_panel = lv_obj_create(screen);
    lv_obj_set_pos(list_panel, 12, 94);
    lv_obj_set_size(list_panel, 286, 310);
    lv_obj_set_style_bg_color(list_panel, lv_color_hex(COLOR_PANEL), 0);
    lv_obj_set_scroll_dir(list_panel, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list_panel, LV_SCROLLBAR_MODE_AUTO);
    preview_panel = lv_obj_create(screen);
    lv_obj_set_pos(preview_panel, 306, 94);
    lv_obj_set_size(preview_panel, 302, 310);
    lv_obj_set_style_bg_color(preview_panel, lv_color_hex(COLOR_PANEL), 0);
    lv_obj_set_scroll_dir(preview_panel, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(preview_panel, LV_SCROLLBAR_MODE_AUTO);
    preview_label = lv_label_create(preview_panel);
    lv_obj_set_pos(preview_label, 8, 8);
    lv_obj_set_width(preview_label, 274);
    lv_label_set_long_mode(preview_label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_color(preview_label, lv_color_hex(COLOR_TEXT), 0);
    for (size_t i = 0; i < ENTRY_CAPACITY; ++i) {
        entries[i].button = lv_button_create(list_panel);
        lv_obj_set_size(entries[i].button, 258, 24);
        lv_obj_set_pos(entries[i].button, 5, (int32_t)(i * 26));
        lv_obj_add_flag(entries[i].button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_event_cb(entries[i].button, entry_clicked, LV_EVENT_CLICKED, &entries[i]);
        entries[i].label = lv_label_create(entries[i].button);
        lv_label_set_text(entries[i].label, "");
        lv_obj_set_pos(entries[i].label, 4, 3);
        entries[i].name_label = lv_label_create(entries[i].button);
        lv_label_set_text(entries[i].name_label, "");
        lv_obj_set_pos(entries[i].name_label, 54, 3);
        if (keyboard_group) lv_group_add_obj(keyboard_group, entries[i].button);
    }
    char current[PATH_CAPACITY];
    if (!getcwd(current, sizeof(current))) copy_text(current, sizeof(current), "/");
    load_directory(current);
    lv_group_focus_obj(path_input);
    while (!lvgl_window_should_close(&window)) lvgl_window_process(&window);
    (void)lvgl_window_close(&window);
    return 0;
}
