#include "lvgl_window.h"
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#define HISTORY_CAPACITY 6144
#define OUTPUT_CAPACITY 4096
#define COMMAND_CAPACITY 256
#define OUTPUT_PATH "/tmp/lvgl-terminal-output"
#define COLOR_BACKGROUND 0x131E29u
#define COLOR_PANEL 0x19232Eu
#define COLOR_TEXT 0xEAF0F5u
#define COLOR_MUTED 0x9EADBAu
#define COLOR_ACCENT 0x499ADBu
static char history[HISTORY_CAPACITY] = "LVGL Terminal\nRun OrionOS shell commands below.\n";
static lv_obj_t *history_panel;
static lv_obj_t *history_label;
static lv_obj_t *command_input;
static lv_group_t *keyboard_group;
static int terminal_running = 1;
static size_t text_length(const char *text) {
    size_t length = 0;
    while (text && text[length]) ++length;
    return length;
}
static void append_history(const char *text) {
    size_t used = text_length(history);
    size_t index = 0;
    while (text && text[index] && used + 1 < sizeof(history)) history[used++] = text[index++];
    history[used] = 0;
}
static void set_history(void) {
    lv_label_set_text(history_label, history);
    lv_obj_scroll_to_y(history_panel, 32767, LV_ANIM_OFF);
}
static void append_prompt(void) {
    char current[256];
    append_history("\n");
    if (getcwd(current, sizeof(current))) {
        append_history(current);
        append_history(" $ ");
    } else {
        append_history("/ $ ");
    }
}
static int read_output(char *output, size_t capacity) {
    int descriptor = open(OUTPUT_PATH, O_RDONLY);
    if (descriptor < 0 || !capacity) {
        if (descriptor >= 0) close(descriptor);
        if (capacity) output[0] = 0;
        return -1;
    }
    size_t used = 0;
    while (used + 1 < capacity) {
        ssize_t amount = read(descriptor, output + used, capacity - used - 1);
        if (amount <= 0) break;
        used += (size_t)amount;
    }
    output[used] = 0;
    close(descriptor);
    return 0;
}
static int run_shell(const char *command, char *output, size_t capacity) {
    int descriptor = open(OUTPUT_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (descriptor < 0) {
        strcpy(output, "terminal: cannot create command output");
        return -1;
    }
    char *arguments[] = {"/bin/sh", "-c", (char *)command, NULL};
    pid_t child = fork();
    if (child < 0) {
        close(descriptor);
        strcpy(output, "terminal: fork failed");
        return -1;
    }
    if (child == 0) {
        if (dup2(descriptor, STDOUT_FILENO) < 0 || dup2(descriptor, STDERR_FILENO) < 0) exit(126);
        execve("/bin/sh", arguments, NULL);
        exit(127);
    }
    int status = 0;
    if (waitpid(child, &status, 0) < 0) {
        close(descriptor);
        strcpy(output, "terminal: wait failed");
        return -1;
    }
    close(descriptor);
    if (read_output(output, capacity) != 0) {
        strcpy(output, "terminal: cannot read command output");
        return -1;
    }
    return status;
}
static int run_command(char *command, char *output, size_t capacity) {
    size_t length = text_length(command);
    while (length && (command[length - 1] == ' ' || command[length - 1] == '\t')) command[--length] = 0;
    while (*command == ' ' || *command == '\t') {
        memmove(command, command + 1, text_length(command));
    }
    if (!strcmp(command, "clear")) {
        history[0] = 0;
        return 1;
    }
    if (!strcmp(command, "help")) {
        strcpy(output, "Commands: help, clear, cd <path>, exit\nOther commands run through /bin/sh.");
        return 0;
    }
    if (!strcmp(command, "exit")) {
        terminal_running = 0;
        return 0;
    }
    if (!strcmp(command, "cd") || !strncmp(command, "cd ", 3) || !strncmp(command, "cd\t", 3)) {
        const char *path = command[2] ? command + 3 : "/";
        if (chdir(path) != 0) {
            strcpy(output, "cd: cannot change directory");
            return -1;
        }
        output[0] = 0;
        return 0;
    }
    return run_shell(command, output, capacity);
}
static void command_ready(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_READY || !terminal_running) return;
    const char *text = lv_textarea_get_text(command_input);
    if (!text || !text[0]) return;
    char command[COMMAND_CAPACITY];
    size_t length = text_length(text);
    if (length >= sizeof(command)) length = sizeof(command) - 1;
    memcpy(command, text, length);
    command[length] = 0;
    append_history(command);
    char output[OUTPUT_CAPACITY];
    output[0] = 0;
    int result = run_command(command, output, sizeof(output));
    if (result != 1 && output[0]) {
        append_history("\n");
        append_history(output);
        if (output[text_length(output) - 1] != '\n') append_history("\n");
    }
    if (terminal_running) append_prompt();
    lv_textarea_set_text(command_input, "");
    lv_group_focus_obj(command_input);
    set_history();
}
int main(int argc, char **argv) {
    struct lvgl_window window;
    if (lvgl_window_open(&window, argc, argv, "LVGL Terminal", 620, 380) != 0) {
        puts("lvgl-terminal: cannot connect to the LVGL desktop");
        return 1;
    }
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "Terminal");
    lv_obj_set_style_text_color(title, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_pos(title, 14, 8);
    history_panel = lv_obj_create(screen);
    lv_obj_set_pos(history_panel, 10, 34);
    lv_obj_set_size(history_panel, 600, 282);
    lv_obj_set_style_bg_color(history_panel, lv_color_hex(COLOR_PANEL), 0);
    lv_obj_set_style_border_color(history_panel, lv_color_hex(COLOR_ACCENT), 0);
    lv_obj_set_scroll_dir(history_panel, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(history_panel, LV_SCROLLBAR_MODE_AUTO);
    history_label = lv_label_create(history_panel);
    lv_label_set_long_mode(history_label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(history_label, 568);
    lv_obj_set_style_text_color(history_label, lv_color_hex(COLOR_TEXT), 0);
    command_input = lv_textarea_create(screen);
    lv_obj_set_pos(command_input, 10, 318);
    lv_obj_set_size(command_input, 600, 48);
    lv_textarea_set_one_line(command_input, true);
    lv_textarea_set_max_length(command_input, COMMAND_CAPACITY - 1);
    lv_textarea_set_placeholder_text(command_input, "Type a command and press Enter");
    lv_obj_set_style_border_color(command_input, lv_color_hex(COLOR_ACCENT), 0);
    lv_obj_add_event_cb(command_input, command_ready, LV_EVENT_READY, NULL);
    keyboard_group = lvgl_window_get_keyboard_group(&window);
    if (keyboard_group) lv_group_add_obj(keyboard_group, command_input);
    lv_group_focus_obj(command_input);
    append_prompt();
    set_history();
    while (terminal_running && !lvgl_window_should_close(&window)) lvgl_window_process(&window);
    (void)lvgl_window_close(&window);
    return 0;
}
