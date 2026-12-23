#include "lvgl_orion.h"
#include "lvgl_wm.h"
int main(void) {
    if (lvgl_orion_init() != 0) return 1;
    int result = lvgl_wm_run();
    lvgl_orion_shutdown();
    return result;
}
