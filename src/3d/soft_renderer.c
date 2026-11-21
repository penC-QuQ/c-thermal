/*
 * soft_renderer.c - 96x96 精简软件 3D 渲染器
 *
 * 裁剪自 skywind3000/mini3d (https://github.com/skywind3000/mini3d)，
 * 保留坐标变换、CVV 检查、梯形扫描线与透视校正插值的思路，
 * 移除 Win32 窗口、纹理、线框、演示场景与动态内存分配。
 *
 * The MIT License (MIT)
 *
 * Copyright (c) 2015 Linwei
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "soft_renderer.h"
#include <math.h>
#include <string.h>

#define SOFT_BG_COLOR          0x18E4U
#define SOFT_FOV_Y             (35.0f * 3.14159265f / 180.0f)
#define SOFT_NEAR              0.5f
#define SOFT_FAR               10.0f
#define SOFT_INV_MODEL_SCALE   (1.0f / 32767.0f)
#define SOFT_INV_NORMAL_SCALE  (1.0f / 127.0f)
#define SOFT_DEPTH_SCALE       32767.5f
#define SOFT_AMBIENT           0.55f
#define SOFT_KEY_INTENSITY     0.55f
#define SOFT_FILL_INTENSITY    0.20f

typedef struct {
    float m[4][4];
} soft_mat4_t;

typedef struct {
    float x, y, z;
} soft_vec3_t;

typedef struct {
    float x, y, z, w;
} soft_vec4_t;

typedef struct {
    soft_mat4_t mvp;
    float half_w;
    float half_h;
    soft_vec3_t key;
    soft_vec3_t fill;
} soft_context_t;

typedef struct {
    float x, y;
    float rhw;
    float r, g, b;
} soft_screen_vert_t;

typedef struct {
    soft_screen_vert_t v1, v2;
} soft_edge_t;

typedef struct {
    float top, bottom;
    soft_edge_t left, right;
} soft_trapezoid_t;

static uint16_t zbuf[SOFT_RENDER_W * SOFT_RENDER_H];

static void soft_vec3_normalize(soft_vec3_t *v)
{
    float len = sqrtf(v->x * v->x + v->y * v->y + v->z * v->z);

    if (len > 0.0f) {
        float inv = 1.0f / len;
        v->x *= inv;
        v->y *= inv;
        v->z *= inv;
    }
}

static void soft_vec3_cross(soft_vec3_t *z, const soft_vec3_t *x, const soft_vec3_t *y)
{
    float cx = x->y * y->z - x->z * y->y;
    float cy = x->z * y->x - x->x * y->z;
    float cz = x->x * y->y - x->y * y->x;

    z->x = cx;
    z->y = cy;
    z->z = cz;
}

static float soft_vec3_dot(const soft_vec3_t *x, const soft_vec3_t *y)
{
    return x->x * y->x + x->y * y->y + x->z * y->z;
}

static void soft_matrix_mul(soft_mat4_t *c, const soft_mat4_t *a, const soft_mat4_t *b)
{
    soft_mat4_t r;
    int i, j;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            r.m[i][j] = a->m[i][0] * b->m[0][j] +
                        a->m[i][1] * b->m[1][j] +
                        a->m[i][2] * b->m[2][j] +
                        a->m[i][3] * b->m[3][j];
        }
    }
    *c = r;
}

static void soft_matrix_apply(soft_vec4_t *y, const soft_vec4_t *x, const soft_mat4_t *m)
{
    soft_vec4_t r;

    r.x = x->x * m->m[0][0] + x->y * m->m[1][0] + x->z * m->m[2][0] + x->w * m->m[3][0];
    r.y = x->x * m->m[0][1] + x->y * m->m[1][1] + x->z * m->m[2][1] + x->w * m->m[3][1];
    r.z = x->x * m->m[0][2] + x->y * m->m[1][2] + x->z * m->m[2][2] + x->w * m->m[3][2];
    r.w = x->x * m->m[0][3] + x->y * m->m[1][3] + x->z * m->m[2][3] + x->w * m->m[3][3];
    *y = r;
}

static void soft_matrix_set_world(soft_mat4_t *m, float cos_yaw, float sin_yaw)
{
    memset(m, 0, sizeof(*m));
    m->m[0][0] = cos_yaw * SOFT_INV_MODEL_SCALE;
    m->m[0][1] = sin_yaw * SOFT_INV_MODEL_SCALE;
    m->m[1][0] = -sin_yaw * SOFT_INV_MODEL_SCALE;
    m->m[1][1] = cos_yaw * SOFT_INV_MODEL_SCALE;
    m->m[2][2] = SOFT_INV_MODEL_SCALE;
    m->m[3][3] = 1.0f;
}

static void soft_matrix_set_lookat(soft_mat4_t *m, const soft_vec3_t *eye, const soft_vec3_t *at, const soft_vec3_t *up)
{
    soft_vec3_t zaxis, xaxis, yaxis;

    zaxis.x = at->x - eye->x;
    zaxis.y = at->y - eye->y;
    zaxis.z = at->z - eye->z;
    soft_vec3_normalize(&zaxis);
    soft_vec3_cross(&xaxis, &zaxis, up);
    soft_vec3_normalize(&xaxis);
    soft_vec3_cross(&yaxis, &xaxis, &zaxis);

    memset(m, 0, sizeof(*m));
    m->m[0][0] = xaxis.x;
    m->m[1][0] = xaxis.y;
    m->m[2][0] = xaxis.z;
    m->m[3][0] = -soft_vec3_dot(&xaxis, eye);

    m->m[0][1] = yaxis.x;
    m->m[1][1] = yaxis.y;
    m->m[2][1] = yaxis.z;
    m->m[3][1] = -soft_vec3_dot(&yaxis, eye);

    m->m[0][2] = zaxis.x;
    m->m[1][2] = zaxis.y;
    m->m[2][2] = zaxis.z;
    m->m[3][2] = -soft_vec3_dot(&zaxis, eye);

    m->m[3][3] = 1.0f;
}

static void soft_matrix_set_perspective(soft_mat4_t *m, float fovy, float aspect, float zn, float zf)
{
    float fax = 1.0f / tanf(fovy * 0.5f);

    memset(m, 0, sizeof(*m));
    m->m[0][0] = fax / aspect;
    m->m[1][1] = fax;
    m->m[2][2] = zf / (zf - zn);
    m->m[3][2] = -zn * zf / (zf - zn);
    m->m[2][3] = 1.0f;
}

/* 把固定世界空间光方向换算到模型空间（等价于法线随 yaw 旋转） */
static void soft_light_dir(soft_vec3_t *dst, float x, float y, float z, float cos_yaw, float sin_yaw)
{
    soft_vec3_t v;

    v.x = x;
    v.y = y;
    v.z = z;
    soft_vec3_normalize(&v);
    dst->x = v.x * cos_yaw + v.y * sin_yaw;
    dst->y = -v.x * sin_yaw + v.y * cos_yaw;
    dst->z = v.z;
}

static void soft_context_init(soft_context_t *ctx, float yaw)
{
    const soft_vec3_t eye = { 0.0f, -2.4f, 0.15f };
    const soft_vec3_t at = { 0.0f, 0.0f, 0.0f };
    const soft_vec3_t up = { 0.0f, 0.0f, 1.0f };
    soft_mat4_t world, view, proj, tmp;
    float cos_yaw = cosf(yaw);
    float sin_yaw = sinf(yaw);

    soft_matrix_set_world(&world, cos_yaw, sin_yaw);
    soft_matrix_set_lookat(&view, &eye, &at, &up);
    soft_matrix_set_perspective(&proj, SOFT_FOV_Y, 1.0f, SOFT_NEAR, SOFT_FAR);
    soft_matrix_mul(&tmp, &world, &view);
    soft_matrix_mul(&ctx->mvp, &tmp, &proj);

    ctx->half_w = (float)SOFT_RENDER_W * 0.5f;
    ctx->half_h = (float)SOFT_RENDER_H * 0.5f;
    soft_light_dir(&ctx->key, -0.35f, -0.75f, 0.55f, cos_yaw, sin_yaw);
    soft_light_dir(&ctx->fill, 0.70f, -0.30f, 0.20f, cos_yaw, sin_yaw);
}

static int soft_check_cvv(const soft_vec4_t *v)
{
    float w = v->w;
    int check = 0;

    if (v->z < 0.0f) check |= 1;
    if (v->z > w) check |= 2;
    if (v->x < -w) check |= 4;
    if (v->x > w) check |= 8;
    if (v->y < -w) check |= 16;
    if (v->y > w) check |= 32;
    return check;
}

static float soft_vertex_shade(const soft_context_t *ctx, const soft_vert_t *v)
{
    float nx = (float)v->nx * SOFT_INV_NORMAL_SCALE;
    float ny = (float)v->ny * SOFT_INV_NORMAL_SCALE;
    float nz = (float)v->nz * SOFT_INV_NORMAL_SCALE;
    float key = nx * ctx->key.x + ny * ctx->key.y + nz * ctx->key.z;
    float fill = nx * ctx->fill.x + ny * ctx->fill.y + nz * ctx->fill.z;
    float shade;

    if (key < 0.0f) key = 0.0f;
    if (fill < 0.0f) fill = 0.0f;
    shade = SOFT_AMBIENT + SOFT_KEY_INTENSITY * key + SOFT_FILL_INTENSITY * fill;
    if (shade > 1.0f) shade = 1.0f;
    return shade;
}

static int soft_project_vertex(const soft_context_t *ctx, const soft_vert_t *src, soft_screen_vert_t *dst)
{
    soft_vec4_t in, clip;
    float rhw;

    in.x = (float)src->x;
    in.y = (float)src->y;
    in.z = (float)src->z;
    in.w = 1.0f;
    soft_matrix_apply(&clip, &in, &ctx->mvp);
    if (soft_check_cvv(&clip) != 0) {
        return 0;
    }

    rhw = 1.0f / clip.w;
    dst->x = (clip.x * rhw + 1.0f) * ctx->half_w;
    dst->y = (1.0f - clip.y * rhw) * ctx->half_h;
    dst->rhw = rhw;
    return 1;
}

static void soft_light_vertex(const soft_context_t *ctx, const soft_vert_t *src, soft_screen_vert_t *dst)
{
    float shade = soft_vertex_shade(ctx, src);
    int r5 = (src->color >> 11) & 0x1F;
    int g6 = (src->color >> 5) & 0x3F;
    int b5 = src->color & 0x1F;

    dst->r = (float)((r5 << 3) | (r5 >> 2)) * shade * dst->rhw;
    dst->g = (float)((g6 << 2) | (g6 >> 4)) * shade * dst->rhw;
    dst->b = (float)((b5 << 3) | (b5 >> 2)) * shade * dst->rhw;
}

static uint16_t soft_depth16(float rhw)
{
    float d = rhw * SOFT_DEPTH_SCALE;

    if (d <= 0.0f) {
        return 0;
    }
    if (d >= 65535.0f) {
        return 65535;
    }
    return (uint16_t)d;
}

static void soft_vertex_interp(soft_screen_vert_t *y, const soft_screen_vert_t *x1, const soft_screen_vert_t *x2, float t)
{
    y->x = x1->x + (x2->x - x1->x) * t;
    y->y = x1->y + (x2->y - x1->y) * t;
    y->rhw = x1->rhw + (x2->rhw - x1->rhw) * t;
    y->r = x1->r + (x2->r - x1->r) * t;
    y->g = x1->g + (x2->g - x1->g) * t;
    y->b = x1->b + (x2->b - x1->b) * t;
}

static int soft_trapezoid_init(soft_trapezoid_t *trap, const soft_screen_vert_t *p1,
                               const soft_screen_vert_t *p2, const soft_screen_vert_t *p3)
{
    const soft_screen_vert_t *p;
    float k, x;

    if (p1->y > p2->y) { p = p1; p1 = p2; p2 = p; }
    if (p1->y > p3->y) { p = p1; p1 = p3; p3 = p; }
    if (p2->y > p3->y) { p = p2; p2 = p3; p3 = p; }
    if (p1->y == p2->y && p1->y == p3->y) return 0;
    if (p1->x == p2->x && p1->x == p3->x) return 0;

    if (p1->y == p2->y) {
        if (p1->x > p2->x) { p = p1; p1 = p2; p2 = p; }
        trap[0].top = p1->y;
        trap[0].bottom = p3->y;
        trap[0].left.v1 = *p1;
        trap[0].left.v2 = *p3;
        trap[0].right.v1 = *p2;
        trap[0].right.v2 = *p3;
        return (trap[0].top < trap[0].bottom) ? 1 : 0;
    }

    if (p2->y == p3->y) {
        if (p2->x > p3->x) { p = p2; p2 = p3; p3 = p; }
        trap[0].top = p1->y;
        trap[0].bottom = p3->y;
        trap[0].left.v1 = *p1;
        trap[0].left.v2 = *p2;
        trap[0].right.v1 = *p1;
        trap[0].right.v2 = *p3;
        return (trap[0].top < trap[0].bottom) ? 1 : 0;
    }

    trap[0].top = p1->y;
    trap[0].bottom = p2->y;
    trap[1].top = p2->y;
    trap[1].bottom = p3->y;

    k = (p3->y - p1->y) / (p2->y - p1->y);
    x = p1->x + (p2->x - p1->x) * k;

    if (x <= p3->x) {
        trap[0].left.v1 = *p1;
        trap[0].left.v2 = *p2;
        trap[0].right.v1 = *p1;
        trap[0].right.v2 = *p3;
        trap[1].left.v1 = *p2;
        trap[1].left.v2 = *p3;
        trap[1].right.v1 = *p1;
        trap[1].right.v2 = *p3;
    } else {
        trap[0].left.v1 = *p1;
        trap[0].left.v2 = *p3;
        trap[0].right.v1 = *p1;
        trap[0].right.v2 = *p2;
        trap[1].left.v1 = *p1;
        trap[1].left.v2 = *p3;
        trap[1].right.v1 = *p2;
        trap[1].right.v2 = *p3;
    }
    return 2;
}

static void soft_trapezoid_edge_interp(const soft_trapezoid_t *trap, float y,
                                       soft_screen_vert_t *left, soft_screen_vert_t *right)
{
    float s1 = trap->left.v2.y - trap->left.v1.y;
    float s2 = trap->right.v2.y - trap->right.v1.y;
    float t1 = (y - trap->left.v1.y) / s1;
    float t2 = (y - trap->right.v1.y) / s2;

    soft_vertex_interp(left, &trap->left.v1, &trap->left.v2, t1);
    soft_vertex_interp(right, &trap->right.v1, &trap->right.v2, t2);
}

static void soft_draw_scanline(uint16_t *fb, int y, const soft_screen_vert_t *left, const soft_screen_vert_t *right)
{
    uint16_t *dst = fb + y * SOFT_RENDER_W;
    uint16_t *depth = zbuf + y * SOFT_RENDER_W;
    float width = right->x - left->x;
    float inv_width;
    int xs, xe, x;

    if (width <= 0.0f) {
        return;
    }

    inv_width = 1.0f / width;
    xs = (int)(left->x + 0.5f);
    xe = (int)(right->x + 0.5f) - 1;
    if (xs < 0) xs = 0;
    if (xe >= SOFT_RENDER_W) xe = SOFT_RENDER_W - 1;

    for (x = xs; x <= xe; x++) {
        float t = ((float)x + 0.5f - left->x) * inv_width;
        float rhw = left->rhw + (right->rhw - left->rhw) * t;
        float inv;
        uint16_t d;
        int r, g, b;

        if (rhw <= 0.0f) {
            continue;
        }
        d = soft_depth16(rhw);
        if (d < depth[x]) {
            continue;
        }
        depth[x] = d;

        inv = 1.0f / rhw;
        r = (int)((left->r + (right->r - left->r) * t) * inv);
        g = (int)((left->g + (right->g - left->g) * t) * inv);
        b = (int)((left->b + (right->b - left->b) * t) * inv);
        if (r < 0) r = 0; else if (r > 255) r = 255;
        if (g < 0) g = 0; else if (g > 255) g = 255;
        if (b < 0) b = 0; else if (b > 255) b = 255;
        dst[x] = (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
    }
}

static void soft_render_trap(uint16_t *fb, const soft_trapezoid_t *trap)
{
    int y;
    int top = (int)(trap->top + 0.5f);
    int bottom = (int)(trap->bottom + 0.5f);

    if (top < 0) top = 0;
    if (bottom > SOFT_RENDER_H) bottom = SOFT_RENDER_H;
    if (top >= bottom) {
        return;
    }

    for (y = top; y < bottom; y++) {
        soft_screen_vert_t left;
        soft_screen_vert_t right;

        soft_trapezoid_edge_interp(trap, (float)y + 0.5f, &left, &right);
        soft_draw_scanline(fb, y, &left, &right);
    }
}

void soft_renderer_clear(uint16_t *fb)
{
    int i;

    if (fb == NULL) {
        return;
    }
    for (i = 0; i < SOFT_RENDER_W * SOFT_RENDER_H; i++) {
        fb[i] = SOFT_BG_COLOR;
    }
    memset(zbuf, 0, sizeof(zbuf));
}

void soft_renderer_draw(uint16_t *fb, const soft_mesh_t *mesh, float yaw)
{
    soft_context_t ctx;
    uint16_t tri;

    if (fb == NULL) {
        return;
    }
    soft_renderer_clear(fb);

    if (mesh == NULL || mesh->verts == NULL || mesh->indices == NULL) {
        return;
    }
    if (mesh->vert_count == 0U || mesh->tri_count == 0U) {
        return;
    }

    soft_context_init(&ctx, yaw);

    for (tri = 0; tri < mesh->tri_count; tri++) {
        const uint16_t *idx = &mesh->indices[(int)tri * 3];
        soft_screen_vert_t p[3];
        soft_trapezoid_t traps[2];
        float area;
        int k, n;

        if (idx[0] >= mesh->vert_count || idx[1] >= mesh->vert_count || idx[2] >= mesh->vert_count) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            if (!soft_project_vertex(&ctx, &mesh->verts[idx[k]], &p[k])) {
                break;
            }
        }
        if (k < 3) {
            continue;
        }

        /* 屏幕空间有符号面积，非负即为背面（模型按 CCW 外向缠绕） */
        area = (p[1].x - p[0].x) * (p[2].y - p[0].y) -
               (p[2].x - p[0].x) * (p[1].y - p[0].y);
        if (area >= 0.0f) {
            continue;
        }

        soft_light_vertex(&ctx, &mesh->verts[idx[0]], &p[0]);
        soft_light_vertex(&ctx, &mesh->verts[idx[1]], &p[1]);
        soft_light_vertex(&ctx, &mesh->verts[idx[2]], &p[2]);

        n = soft_trapezoid_init(traps, &p[0], &p[1], &p[2]);
        if (n > 0) {
            soft_render_trap(fb, &traps[0]);
        }
        if (n > 1) {
            soft_render_trap(fb, &traps[1]);
        }
    }
}
