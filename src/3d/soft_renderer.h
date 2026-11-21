#ifndef __SOFT_RENDERER_H_
#define __SOFT_RENDERER_H_

#include <stdint.h>

#define SOFT_RENDER_W 96
#define SOFT_RENDER_H 96

typedef struct {
    int16_t x, y, z;
    int8_t nx, ny, nz;
    uint16_t color;   /* RGB565 */
} soft_vert_t;

typedef struct {
    const soft_vert_t *verts;
    uint16_t vert_count;
    const uint16_t *indices;
    uint16_t tri_count;
} soft_mesh_t;

#define SOFT_DRAW_SHADED          0x01
#define SOFT_DRAW_ADDITIVE        0x02
#define SOFT_DRAW_NO_CULL         0x04
#define SOFT_DRAW_NO_DEPTH_WRITE  0x08
#define SOFT_DRAW_NO_DEPTH_TEST   0x10

typedef struct {
    const soft_mesh_t *mesh;
    float scale;
    float yaw;
    float offset_x, offset_y, offset_z;
    float crack;
    float explode;
    float glow;
    uint16_t flat_color;
    float flat_intensity;
    uint8_t flags;
} soft_draw_item_t;

typedef struct {
    float x, y, z;
    uint16_t color;
    uint8_t size;
} soft_point_t;

void soft_renderer_clear(uint16_t *fb);
void soft_renderer_draw(uint16_t *fb, const soft_mesh_t *mesh, float yaw);
void soft_renderer_begin(uint16_t *fb, int16_t shift_x, int16_t shift_y);
void soft_renderer_draw_item(const soft_draw_item_t *item);
void soft_renderer_draw_points(const soft_point_t *points, uint16_t count);
void soft_renderer_fill(uint16_t *fb, uint16_t color, uint8_t alpha);
void soft_renderer_end(void);

#endif
