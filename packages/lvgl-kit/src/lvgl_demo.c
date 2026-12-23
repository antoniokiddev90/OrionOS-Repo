#include "lvgl_window.h"
#include <stdint.h>
#include <stdio.h>
static lv_obj_t *counter_label;
static uint32_t count;
static void update_counter(void) {
    char text[48];
    static const char prefix[] = "Button presses: ";
    char digits[10];
    size_t position = 0;
    while (prefix[position]) {
        text[position] = prefix[position];
        ++position;
    }
    uint32_t value = count;
    size_t digit_count = 0;
    do {
        digits[digit_count++] = (char)('0' + value % 10);
        value /= 10;
    } while (value && digit_count < sizeof(digits));
    while (digit_count) text[position++] = digits[--digit_count];
    text[position] = 0;
    lv_label_set_text(counter_label, text);
}
static void count_click(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    ++count;
    update_counter();
}
int main(int argc, char **argv) {
    struct lvgl_window window;
    if (lvgl_window_open(&window, argc, argv, "LVGL-Kit Application Demo", 480, 320) != 0) {
        puts("lvgl-demo: cannot connect to the LVGL desktop");
        return 1;
    }
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x18232E), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "LVGL Window Client");
    lv_obj_set_style_text_color(title, lv_color_hex(0xEAF0F5), 0);
    lv_obj_set_pos(title, 24, 20);
    lv_obj_t *detail = lv_label_create(screen);
    lv_label_set_text(detail, "This app is rendered in its own LVGL surface.");
    lv_obj_set_style_text_color(detail, lv_color_hex(0x9EADBA), 0);
    lv_obj_set_pos(detail, 24, 52);
    counter_label = lv_label_create(screen);
    update_counter();
    lv_obj_set_style_text_color(counter_label, lv_color_hex(0xEAF0F5), 0);
    lv_obj_set_pos(counter_label, 24, 104);
    lv_obj_t *button = lv_button_create(screen);
    lv_obj_set_pos(button, 24, 146);
    lv_obj_set_size(button, 176, 42);
    lv_obj_add_event_cb(button, count_click, LV_EVENT_CLICKED, NULL);
    lv_group_add_obj(lvgl_window_get_keyboard_group(&window), button);
    lv_obj_t *button_label = lv_label_create(button);
    lv_label_set_text(button_label, "Count a press");
    lv_obj_center(button_label);
    lv_obj_t *text_area = lv_textarea_create(screen);
    lv_obj_set_pos(text_area, 24, 212);
    lv_obj_set_size(text_area, 320, 42);
    lv_textarea_set_one_line(text_area, true);
    lv_textarea_set_placeholder_text(text_area, "Type in this LVGL text field");
    lv_group_add_obj(lvgl_window_get_keyboard_group(&window), text_area);
    lv_group_focus_obj(text_area);
    lv_obj_t *hint = lv_label_create(screen);
    lv_label_set_text(hint, "Drag the title bar, resize the corner, or minimize this window.");
    lv_obj_set_style_text_color(hint, lv_color_hex(0x9EADBA), 0);
    lv_obj_set_pos(hint, 24, 276);
    while (!lvgl_window_should_close(&window)) lvgl_window_process(&window);
    (void)lvgl_window_close(&window);
    return 0;
}
