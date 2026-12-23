#include "lvgl_window.h"
#include <stdint.h>
#include <stdio.h>
#define FIELD_WIDTH 480
#define FIELD_HEIGHT 220
#define PADDLE_WIDTH 10
#define PADDLE_HEIGHT 48
#define BALL_SIZE 12
#define COLOR_BACKGROUND 0x131E29u
#define COLOR_PANEL 0x19232Eu
#define COLOR_TEXT 0xEAF0F5u
#define COLOR_PADDLE 0x67B5EAu
#define COLOR_BALL 0xF0A24Bu
static lv_obj_t *field;
static lv_obj_t *player_paddle;
static lv_obj_t *opponent_paddle;
static lv_obj_t *ball_object;
static lv_obj_t *score_label;
static lv_obj_t *status_label;
static int player_y;
static int opponent_y;
static int ball_x;
static int ball_y;
static int velocity_x;
static int velocity_y;
static int player_score;
static int opponent_score;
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
static void render(void) {
    lv_obj_set_pos(player_paddle, 16, player_y);
    lv_obj_set_pos(opponent_paddle, FIELD_WIDTH - 26, opponent_y);
    lv_obj_set_pos(ball_object, ball_x, ball_y);
}
static void update_score(void) {
    char score[64];
    size_t position = 0;
    const char *player = "Player ";
    while (*player) score[position++] = *player++;
    append_number(score, &position, (unsigned int)player_score);
    const char *computer = "   Computer ";
    while (*computer) score[position++] = *computer++;
    append_number(score, &position, (unsigned int)opponent_score);
    lv_label_set_text(score_label, score);
}
static void serve(int direction) {
    ball_x = FIELD_WIDTH / 2 - BALL_SIZE / 2;
    ball_y = FIELD_HEIGHT / 2 - BALL_SIZE / 2;
    velocity_x = direction * 4;
    velocity_y = 2;
    player_y = FIELD_HEIGHT / 2 - PADDLE_HEIGHT / 2;
    opponent_y = player_y;
    render();
}
static void move_player(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    int direction = (int)(intptr_t)lv_event_get_user_data(event);
    player_y += direction * 24;
    if (player_y < 0) player_y = 0;
    if (player_y > FIELD_HEIGHT - PADDLE_HEIGHT) player_y = FIELD_HEIGHT - PADDLE_HEIGHT;
    render();
}
static void restart_game(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    player_score = 0;
    opponent_score = 0;
    update_score();
    lv_label_set_text(status_label, "Move your paddle to return the ball.");
    serve(1);
}
static void create_button(lv_obj_t *screen, const char *text, int x, int width, int direction, lv_event_cb_t callback) {
    lv_obj_t *button = lv_button_create(screen);
    lv_obj_set_pos(button, x, 285);
    lv_obj_set_size(button, width, 34);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, (void *)(intptr_t)direction);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
}
static void step_game(void) {
    ball_x += velocity_x;
    ball_y += velocity_y;
    if (ball_y <= 0) {
        ball_y = 0;
        velocity_y = -velocity_y;
    }
    if (ball_y + BALL_SIZE >= FIELD_HEIGHT) {
        ball_y = FIELD_HEIGHT - BALL_SIZE;
        velocity_y = -velocity_y;
    }
    if (velocity_x < 0 && ball_x <= 16 + PADDLE_WIDTH && ball_x >= 16 && ball_y + BALL_SIZE >= player_y && ball_y <= player_y + PADDLE_HEIGHT) {
        ball_x = 16 + PADDLE_WIDTH;
        velocity_x = -velocity_x;
        velocity_y = ((ball_y + BALL_SIZE / 2) - (player_y + PADDLE_HEIGHT / 2)) / 5;
        if (!velocity_y) velocity_y = 1;
    }
    if (velocity_x > 0 && ball_x + BALL_SIZE >= FIELD_WIDTH - 26 && ball_x <= FIELD_WIDTH - 16 && ball_y + BALL_SIZE >= opponent_y && ball_y <= opponent_y + PADDLE_HEIGHT) {
        ball_x = FIELD_WIDTH - 26 - BALL_SIZE;
        velocity_x = -velocity_x;
        velocity_y = ((ball_y + BALL_SIZE / 2) - (opponent_y + PADDLE_HEIGHT / 2)) / 6;
        if (!velocity_y) velocity_y = -1;
    }
    int target = ball_y + BALL_SIZE / 2 - PADDLE_HEIGHT / 2;
    if (opponent_y < target) opponent_y += 2;
    else if (opponent_y > target) opponent_y -= 2;
    if (opponent_y < 0) opponent_y = 0;
    if (opponent_y > FIELD_HEIGHT - PADDLE_HEIGHT) opponent_y = FIELD_HEIGHT - PADDLE_HEIGHT;
    if (ball_x < -BALL_SIZE) {
        ++opponent_score;
        update_score();
        serve(1);
    } else if (ball_x > FIELD_WIDTH) {
        ++player_score;
        update_score();
        serve(-1);
    }
    render();
}
int main(int argc, char **argv) {
    struct lvgl_window window;
    if (lvgl_window_open(&window, argc, argv, "LVGL Pong", 500, 330) != 0) {
        puts("lvgl-pong: cannot connect to the LVGL desktop");
        return 1;
    }
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "Pong");
    lv_obj_set_style_text_color(title, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_pos(title, 12, 7);
    score_label = lv_label_create(screen);
    lv_obj_set_style_text_color(score_label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_pos(score_label, 95, 7);
    field = lv_obj_create(screen);
    lv_obj_set_pos(field, 10, 38);
    lv_obj_set_size(field, FIELD_WIDTH, FIELD_HEIGHT);
    lv_obj_set_style_bg_color(field, lv_color_hex(COLOR_PANEL), 0);
    lv_obj_set_style_border_width(field, 0, 0);
    player_paddle = lv_obj_create(field);
    lv_obj_set_size(player_paddle, PADDLE_WIDTH, PADDLE_HEIGHT);
    lv_obj_set_style_bg_color(player_paddle, lv_color_hex(COLOR_PADDLE), 0);
    lv_obj_set_style_border_width(player_paddle, 0, 0);
    opponent_paddle = lv_obj_create(field);
    lv_obj_set_size(opponent_paddle, PADDLE_WIDTH, PADDLE_HEIGHT);
    lv_obj_set_style_bg_color(opponent_paddle, lv_color_hex(COLOR_PADDLE), 0);
    lv_obj_set_style_border_width(opponent_paddle, 0, 0);
    ball_object = lv_obj_create(field);
    lv_obj_set_size(ball_object, BALL_SIZE, BALL_SIZE);
    lv_obj_set_style_bg_color(ball_object, lv_color_hex(COLOR_BALL), 0);
    lv_obj_set_style_border_width(ball_object, 0, 0);
    status_label = lv_label_create(screen);
    lv_label_set_text(status_label, "Move your paddle to return the ball.");
    lv_obj_set_style_text_color(status_label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_pos(status_label, 12, 260);
    create_button(screen, "Up", 12, 94, -1, move_player);
    create_button(screen, "Down", 112, 94, 1, move_player);
    create_button(screen, "Restart", 344, 144, 0, restart_game);
    player_score = 0;
    opponent_score = 0;
    update_score();
    serve(1);
    uint32_t previous_step = lv_tick_get();
    while (!lvgl_window_should_close(&window)) {
        lvgl_window_process(&window);
        uint32_t now = lv_tick_get();
        if (now - previous_step >= 18) {
            previous_step = now;
            step_game();
        }
    }
    (void)lvgl_window_close(&window);
    return 0;
}
