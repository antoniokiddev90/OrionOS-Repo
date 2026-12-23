#ifndef LVGL_ORION_H
#define LVGL_ORION_H
#include "lvgl.h"
#include <stdint.h>
typedef void (*lvgl_orion_key_cb_t)(uint16_t code, int32_t value, uint64_t ticks);
int lvgl_orion_init(void);
void lvgl_orion_shutdown(void);
void lvgl_orion_run(void);
void lvgl_orion_step(void);
void lvgl_orion_stop(void);
int lvgl_orion_suspend_display(void);
int lvgl_orion_resume_display(void);
void lvgl_orion_set_key_callback(lvgl_orion_key_cb_t callback);
void lvgl_orion_set_pointer_cursor(lv_obj_t *cursor);
void lvgl_orion_set_keyboard_navigation(int enabled);
lv_display_t *lvgl_orion_get_display(void);
lv_group_t *lvgl_orion_get_keyboard_group(void);
#endif
