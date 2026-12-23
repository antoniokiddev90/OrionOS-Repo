#include "lvgl_window.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define EXPRESSION_CAPACITY 128
#define COLOR_BACKGROUND 0x131E29u
#define COLOR_TEXT 0xEAF0F5u
#define COLOR_ACCENT 0x499ADBu
static lv_obj_t *expression_input;
static lv_obj_t *result_label;
static lv_group_t *keyboard_group;
static const char *cursor;
static int parse_error;
static void skip_spaces(void) {
    while (*cursor == ' ' || *cursor == '\t') ++cursor;
}
static int64_t parse_expression(void);
static int64_t parse_factor(void) {
    skip_spaces();
    if (*cursor == '+') {
        ++cursor;
        return parse_factor();
    }
    if (*cursor == '-') {
        ++cursor;
        return -parse_factor();
    }
    if (*cursor == '(') {
        ++cursor;
        int64_t value = parse_expression();
        skip_spaces();
        if (*cursor != ')') parse_error = 1;
        else ++cursor;
        return value;
    }
    if (*cursor < '0' || *cursor > '9') {
        parse_error = 1;
        return 0;
    }
    int64_t value = 0;
    while (*cursor >= '0' && *cursor <= '9') {
        value = value * 10 + (*cursor - '0');
        ++cursor;
    }
    return value;
}
static int64_t parse_term(void) {
    int64_t value = parse_factor();
    while (!parse_error) {
        skip_spaces();
        char operation = *cursor;
        if (operation != '*' && operation != '/') break;
        ++cursor;
        int64_t right = parse_factor();
        if (operation == '*') value *= right;
        else if (!right) parse_error = 1;
        else value /= right;
    }
    return value;
}
static int64_t parse_expression(void) {
    int64_t value = parse_term();
    while (!parse_error) {
        skip_spaces();
        char operation = *cursor;
        if (operation != '+' && operation != '-') break;
        ++cursor;
        int64_t right = parse_term();
        if (operation == '+') value += right;
        else value -= right;
    }
    return value;
}
static void format_integer(char *output, uint64_t magnitude, int negative) {
    char digits[24];
    size_t count = 0;
    size_t position = 0;
    do {
        digits[count++] = (char)('0' + magnitude % 10);
        magnitude /= 10;
    } while (magnitude && count < sizeof(digits));
    if (negative) output[position++] = '-';
    while (count) output[position++] = digits[--count];
    output[position] = 0;
}
static void calculate(void) {
    const char *text = lv_textarea_get_text(expression_input);
    if (!text || !text[0]) {
        lv_label_set_text(result_label, "Enter an expression.");
        return;
    }
    cursor = text;
    parse_error = 0;
    int64_t value = parse_expression();
    skip_spaces();
    if (parse_error || *cursor) {
        lv_label_set_text(result_label, "Invalid expression or division by zero.");
        return;
    }
    char result[64];
    uint64_t magnitude = value < 0 ? (uint64_t)(-(value + 1)) + 1 : (uint64_t)value;
    format_integer(result, magnitude, value < 0);
    lv_label_set_text(result_label, result);
}
static void keypad_clicked(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const char *token = (const char *)lv_event_get_user_data(event);
    if (!token) return;
    if (!strcmp(token, "C")) {
        lv_textarea_set_text(expression_input, "");
        lv_label_set_text(result_label, "Ready");
    } else if (!strcmp(token, "=")) {
        calculate();
    } else {
        if (strlen(lv_textarea_get_text(expression_input)) + strlen(token) < EXPRESSION_CAPACITY) lv_textarea_add_text(expression_input, token);
        lv_group_focus_obj(expression_input);
    }
}
static void create_key(lv_obj_t *screen, const char *text, int32_t column, int32_t row) {
    lv_obj_t *button = lv_button_create(screen);
    lv_obj_set_pos(button, 20 + column * 82, 150 + row * 64);
    lv_obj_set_size(button, 74, 54);
    lv_obj_add_event_cb(button, keypad_clicked, LV_EVENT_CLICKED, (void *)text);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    if (keyboard_group) lv_group_add_obj(keyboard_group, button);
}
int main(int argc, char **argv) {
    struct lvgl_window window;
    if (lvgl_window_open(&window, argc, argv, "LVGL Calculator", 360, 420) != 0) {
        puts("lvgl-calculator: cannot connect to the LVGL desktop");
        return 1;
    }
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    keyboard_group = lvgl_window_get_keyboard_group(&window);
    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "Calculator");
    lv_obj_set_style_text_color(title, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_pos(title, 20, 12);
    expression_input = lv_textarea_create(screen);
    lv_obj_set_pos(expression_input, 20, 42);
    lv_obj_set_size(expression_input, 320, 42);
    lv_textarea_set_one_line(expression_input, true);
    lv_textarea_set_max_length(expression_input, EXPRESSION_CAPACITY - 1);
    lv_textarea_set_placeholder_text(expression_input, "0");
    lv_obj_set_style_border_color(expression_input, lv_color_hex(COLOR_ACCENT), 0);
    if (keyboard_group) lv_group_add_obj(keyboard_group, expression_input);
    result_label = lv_label_create(screen);
    lv_label_set_text(result_label, "Ready");
    lv_obj_set_style_text_color(result_label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_pos(result_label, 22, 100);
    static const char *keys[4][4] = {
        {"7", "8", "9", "/"},
        {"4", "5", "6", "*"},
        {"1", "2", "3", "-"},
        {"C", "0", "=", "+"}
    };
    for (int row = 0; row < 4; ++row) for (int column = 0; column < 4; ++column) create_key(screen, keys[row][column], column, row);
    lv_group_focus_obj(expression_input);
    while (!lvgl_window_should_close(&window)) lvgl_window_process(&window);
    (void)lvgl_window_close(&window);
    return 0;
}
