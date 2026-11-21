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

void soft_renderer_clear(uint16_t *fb);
void soft_renderer_draw(uint16_t *fb, const soft_mesh_t *mesh, float yaw);

#endif
