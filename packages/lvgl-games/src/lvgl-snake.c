#include "lvgl_window.h"
#include <stdint.h>
#include <stdio.h>
#define GRID_WIDTH 20
#define GRID_HEIGHT 15
#define GRID_SIZE (GRID_WIDTH * GRID_HEIGHT)
#define CELL_SIZE 14
#define COLOR_BACKGROUND 0x131E29u
#define COLOR_PANEL 0x19232Eu
#define COLOR_TEXT 0xEAF0F5u
#define COLOR_SNAKE 0x58C891u
#define COLOR_FOOD 0xF0A24Bu
#define COLOR_EMPTY 0x263441u
static lv_obj_t *cells[GRID_SIZE];
static lv_obj_t *score_label;
static lv_obj_t *status_label;
static int snake_x[GRID_SIZE];
static int snake_y[GRID_SIZE];
static int snake_length;
static int direction_x;
static int direction_y;
static int food_x;
static int food_y;
static int score;
static int running;
static uint32_t random_state;
static uint32_t next_random(void) {
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}
static void append_number(char *output, size_t *position, unsigned int value) {
    char digits[16];
    size_t count = 0;
    do {
        digits[count++] = (char)('0' + value % 10);
        value /= 10;
    } while (value && count < sizeof(digits));
    while (count) output[(*position)++] = digits[--count];
    output[*position] = 0;
}
static int occupied(int x, int y) {
    for (int i = 0; i < snake_length; ++i) if (snake_x[i] == x && snake_y[i] == y) return 1;
    return 0;
}
static void place_food(void) {
    for (int attempts = 0; attempts < GRID_SIZE * 2; ++attempts) {
        food_x = (int)(next_random() % GRID_WIDTH);
        food_y = (int)(next_random() % GRID_HEIGHT);
        if (!occupied(food_x, food_y)) return;
    }
}
static void render_board(void) {
    for (int i = 0; i < GRID_SIZE; ++i) lv_obj_set_style_bg_color(cells[i], lv_color_hex(COLOR_EMPTY), 0);
    for (int i = 0; i < snake_length; ++i) {
        int index = snake_y[i] * GRID_WIDTH + snake_x[i];
        lv_obj_set_style_bg_color(cells[index], lv_color_hex(i ? COLOR_SNAKE : 0xA7F2C9u), 0);
    }
    lv_obj_set_style_bg_color(cells[food_y * GRID_WIDTH + food_x], lv_color_hex(COLOR_FOOD), 0);
}
static void reset_game(void) {
    snake_length = 4;
    direction_x = 1;
    direction_y = 0;
    score = 0;
    running = 1;
    for (int i = 0; i < snake_length; ++i) {
        snake_x[i] = 8 - i;
        snake_y[i] = 7;
    }
    place_food();
    lv_label_set_text(status_label, "Use the direction buttons to steer.");
    lv_label_set_text(score_label, "Score: 0");
    render_board();
}
static void set_direction(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    int direction = (int)(intptr_t)lv_event_get_user_data(event);
    if (direction == 0 && direction_y == 0) { direction_x = 0; direction_y = -1; }
    if (direction == 1 && direction_y == 0) { direction_x = 0; direction_y = 1; }
    if (direction == 2 && direction_x == 0) { direction_x = -1; direction_y = 0; }
    if (direction == 3 && direction_x == 0) { direction_x = 1; direction_y = 0; }
}
static void restart_clicked(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) reset_game();
}
static void make_button(lv_obj_t *screen, const char *text, int x, int y, int width, int direction, lv_event_cb_t callback) {
    lv_obj_t *button = lv_button_create(screen);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, width, 34);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, (void *)(intptr_t)direction);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
}
static void game_step(void) {
    int next_x = snake_x[0] + direction_x;
    int next_y = snake_y[0] + direction_y;
    int eating = next_x == food_x && next_y == food_y;
    if (next_x < 0 || next_y < 0 || next_x >= GRID_WIDTH || next_y >= GRID_HEIGHT || (occupied(next_x, next_y) && (eating || next_x != snake_x[snake_length - 1] || next_y != snake_y[snake_length - 1]))) {
        running = 0;
        lv_label_set_text(status_label, "Game over. Press Restart to play again.");
        return;
    }
    int new_length = eating && snake_length < GRID_SIZE ? snake_length + 1 : snake_length;
    for (int i = new_length - 1; i > 0; --i) {
        snake_x[i] = snake_x[i - 1];
        snake_y[i] = snake_y[i - 1];
    }
    snake_x[0] = next_x;
    snake_y[0] = next_y;
    snake_length = new_length;
    if (eating) {
        score += 10;
        char score_text[32];
        const char *prefix = "Score: ";
        size_t position = 0;
        while (*prefix) score_text[position++] = *prefix++;
        append_number(score_text, &position, (unsigned int)score);
        lv_label_set_text(score_label, score_text);
        place_food();
    }
    render_board();
}
int main(int argc, char **argv) {
    struct lvgl_window window;
    if (lvgl_window_open(&window, argc, argv, "LVGL Snake", 500, 330) != 0) {
        puts("lvgl-snake: cannot connect to the LVGL desktop");
        return 1;
    }
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "Snake");
    lv_obj_set_style_text_color(title, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_pos(title, 14, 8);
    score_label = lv_label_create(screen);
    lv_label_set_text(score_label, "Score: 0");
    lv_obj_set_style_text_color(score_label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_pos(score_label, 110, 8);
    status_label = lv_label_create(screen);
    lv_obj_set_style_text_color(status_label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_pos(status_label, 14, 295);
    lv_obj_t *board = lv_obj_create(screen);
    lv_obj_set_pos(board, 12, 34);
    lv_obj_set_size(board, GRID_WIDTH * CELL_SIZE + 2, GRID_HEIGHT * CELL_SIZE + 2);
    lv_obj_set_style_bg_color(board, lv_color_hex(COLOR_PANEL), 0);
    for (int y = 0; y < GRID_HEIGHT; ++y) for (int x = 0; x < GRID_WIDTH; ++x) {
        int index = y * GRID_WIDTH + x;
        cells[index] = lv_obj_create(board);
        lv_obj_set_pos(cells[index], x * CELL_SIZE + 1, y * CELL_SIZE + 1);
        lv_obj_set_size(cells[index], CELL_SIZE - 1, CELL_SIZE - 1);
        lv_obj_set_style_bg_color(cells[index], lv_color_hex(COLOR_EMPTY), 0);
        lv_obj_set_style_border_width(cells[index], 0, 0);
    }
    make_button(screen, "Up", 314, 75, 140, 0, set_direction);
    make_button(screen, "Down", 314, 116, 140, 1, set_direction);
    make_button(screen, "Left", 314, 157, 140, 2, set_direction);
    make_button(screen, "Right", 314, 198, 140, 3, set_direction);
    make_button(screen, "Restart", 314, 242, 140, 0, restart_clicked);
    random_state = (uint32_t)lv_tick_get() ^ 0xA713D25Bu;
    if (!random_state) random_state = 1;
    reset_game();
    uint32_t previous_step = lv_tick_get();
    while (!lvgl_window_should_close(&window)) {
        lvgl_window_process(&window);
        uint32_t now = lv_tick_get();
        if (running && now - previous_step >= 170) {
            previous_step = now;
            game_step();
        }
    }
    (void)lvgl_window_close(&window);
    return 0;
}
