#include "bezier3.h"
#include "log.h"
#include "FreeRTOS.h"


struct bezier* anim_path_bezier3_create(lv_anim_t *a,  int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    struct bezier *bezier = pvPortMalloc(sizeof(struct bezier));
    bezier->x1 = x1;
    bezier->y1 = y1;
    bezier->x2 = x2;
    bezier->y2 = y2;

    a->user_data = (void*)bezier;

    return bezier;
}

int32_t anim_path_bezier3_cb(const lv_anim_t * a)
{
    uint32_t t = lv_map(a->act_time, 0, a->duration, 0, 1024);
    struct bezier* bezier = (struct bezier*)(a->user_data);
    
    int32_t step = lv_cubic_bezier(t, bezier->x1, bezier->y1, bezier->x2, bezier->y2);

    if (t == 1024) {
        vPortFree((void*)bezier);
    }
    
    int32_t new_value = step * (a->end_value - a->start_value);
    new_value = new_value >> 10;
    new_value += a->start_value;
    
    return new_value;
}