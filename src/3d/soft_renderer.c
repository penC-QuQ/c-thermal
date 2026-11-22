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
#define SOFT_CRACK_ORIGIN_X    0.0f
#define SOFT_CRACK_ORIGIN_Y    (-0.35f)
#define SOFT_CRACK_ORIGIN_Z    0.45f
#define SOFT_CRACK_RADIUS      1.4f
#define SOFT_GLOW_R            255.0f
#define SOFT_GLOW_G            240.0f
#define SOFT_GLOW_B            245.0f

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
    float cos_yaw;
    float sin_yaw;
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

/* 顶点缓存上限（16 字节/项，控制在 16KB 预算内） */
#define SOFT_VCACHE_MAX        1280

#define SOFT_INLINE static inline __attribute__((always_inline))

/* 放在 .ramfunc 段：由 scatter 文件拷到 SRAM 执行，避开 Flash 取指等待 */
#define SOFT_RAMFUNC __attribute__((section(".ramfunc")))

/* 缓存顶点：屏幕坐标 + 1/w + 已着色颜色（rhw == 0 表示该顶点投影失败） */
typedef struct {
    float x, y, rhw;
    float r, g, b;
} soft_cvert_t;

static uint16_t zbuf[SOFT_RENDER_W * SOFT_RENDER_H];
static uint16_t *soft_fb;
static int16_t soft_shift_x;
static int16_t soft_shift_y;
static soft_mat4_t soft_view;
static soft_mat4_t soft_proj;
static soft_mat4_t soft_view_proj;
static uint8_t soft_flags;
static uint8_t soft_camera_ready;
static soft_cvert_t soft_vcache[SOFT_VCACHE_MAX];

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

SOFT_INLINE void soft_matrix_apply(soft_vec4_t *y, const soft_vec4_t *x, const soft_mat4_t *m)
{
    soft_vec4_t r;

    r.x = x->x * m->m[0][0] + x->y * m->m[1][0] + x->z * m->m[2][0] + x->w * m->m[3][0];
    r.y = x->x * m->m[0][1] + x->y * m->m[1][1] + x->z * m->m[2][1] + x->w * m->m[3][1];
    r.z = x->x * m->m[0][2] + x->y * m->m[1][2] + x->z * m->m[2][2] + x->w * m->m[3][2];
    r.w = x->x * m->m[0][3] + x->y * m->m[1][3] + x->z * m->m[2][3] + x->w * m->m[3][3];
    *y = r;
}

static void soft_matrix_set_world(soft_mat4_t *m, float scale, float cos_yaw, float sin_yaw,
                                  float ox, float oy, float oz)
{
    float s = scale * SOFT_INV_MODEL_SCALE;

    memset(m, 0, sizeof(*m));
    m->m[0][0] = cos_yaw * s;
    m->m[0][1] = sin_yaw * s;
    m->m[1][0] = -sin_yaw * s;
    m->m[1][1] = cos_yaw * s;
    m->m[2][2] = s;
    m->m[3][0] = ox;
    m->m[3][1] = oy;
    m->m[3][2] = oz;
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

static void soft_camera_init(void)
{
    const soft_vec3_t eye = { 0.0f, -2.4f, 0.15f };
    const soft_vec3_t at = { 0.0f, 0.0f, 0.0f };
    const soft_vec3_t up = { 0.0f, 0.0f, 1.0f };

    if (soft_camera_ready) {
        return;
    }
    soft_matrix_set_lookat(&soft_view, &eye, &at, &up);
    soft_matrix_set_perspective(&soft_proj, SOFT_FOV_Y, 1.0f, SOFT_NEAR, SOFT_FAR);
    soft_matrix_mul(&soft_view_proj, &soft_view, &soft_proj);
    soft_camera_ready = 1;
}

static void soft_context_init(soft_context_t *ctx, const soft_draw_item_t *item)
{
    soft_mat4_t world, tmp;
    float cos_yaw = cosf(item->yaw);
    float sin_yaw = sinf(item->yaw);

    soft_matrix_set_world(&world, item->scale, cos_yaw, sin_yaw,
                          item->offset_x, item->offset_y, item->offset_z);
    soft_matrix_mul(&tmp, &world, &soft_view);
    soft_matrix_mul(&ctx->mvp, &tmp, &soft_proj);

    ctx->half_w = (float)SOFT_RENDER_W * 0.5f;
    ctx->half_h = (float)SOFT_RENDER_H * 0.5f;
    ctx->cos_yaw = cos_yaw;
    ctx->sin_yaw = sin_yaw;
    soft_light_dir(&ctx->key, -0.35f, -0.75f, 0.55f, cos_yaw, sin_yaw);
    soft_light_dir(&ctx->fill, 0.70f, -0.30f, 0.20f, cos_yaw, sin_yaw);
}

SOFT_INLINE int soft_check_cvv(const soft_vec4_t *v)
{
    float w = v->w;
    int check = 0;

    if (!(v->z >= 0.0f)) check |= 1;
    if (!(v->z <= w)) check |= 2;
    if (!(v->x >= -w)) check |= 4;
    if (!(v->x <= w)) check |= 8;
    if (!(v->y >= -w)) check |= 16;
    if (!(v->y <= w)) check |= 32;
    return check;
}

SOFT_INLINE float soft_vertex_shade(const soft_context_t *ctx, const soft_vert_t *v)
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

SOFT_INLINE int soft_project_pos(const soft_context_t *ctx, float x, float y, float z, soft_screen_vert_t *dst)
{
    soft_vec4_t in, clip;
    float rhw;

    in.x = x;
    in.y = y;
    in.z = z;
    in.w = 1.0f;
    soft_matrix_apply(&clip, &in, &ctx->mvp);
    if (!(clip.w > 0.55f) || soft_check_cvv(&clip) != 0) {
        return 0;
    }

    rhw = 1.0f / clip.w;
    dst->x = (clip.x * rhw + 1.0f) * ctx->half_w + (float)soft_shift_x;
    dst->y = (1.0f - clip.y * rhw) * ctx->half_h + (float)soft_shift_y;
    dst->rhw = rhw;
    return 1;
}

SOFT_INLINE int soft_project_vertex(const soft_context_t *ctx, const soft_vert_t *src, soft_screen_vert_t *dst)
{
    return soft_project_pos(ctx, (float)src->x, (float)src->y, (float)src->z, dst);
}

SOFT_INLINE void soft_light_vertex(const soft_context_t *ctx, const soft_vert_t *src, soft_screen_vert_t *dst, float glow)
{
    float shade = soft_vertex_shade(ctx, src);
    int r5 = (src->color >> 11) & 0x1F;
    int g6 = (src->color >> 5) & 0x3F;
    int b5 = src->color & 0x1F;

    /* 屏幕空间仿射顶点色：不再乘 rhw，像素阶段也不必再做一次除法 */
    dst->r = (float)((r5 << 3) | (r5 >> 2)) * shade;
    dst->g = (float)((g6 << 2) | (g6 >> 4)) * shade;
    dst->b = (float)((b5 << 3) | (b5 >> 2)) * shade;

    if (glow > 0.0f) {
        float g = glow > 1.0f ? 1.0f : glow;
        dst->r += (SOFT_GLOW_R - dst->r) * g;
        dst->g += (SOFT_GLOW_G - dst->g) * g;
        dst->b += (SOFT_GLOW_B - dst->b) * g;
    }
}

SOFT_INLINE void soft_flat_vertex(const soft_draw_item_t *item, soft_screen_vert_t *dst)
{
    int r5 = (item->flat_color >> 11) & 0x1F;
    int g6 = (item->flat_color >> 5) & 0x3F;
    int b5 = item->flat_color & 0x1F;
    float k = item->flat_intensity;

    dst->r = (float)((r5 << 3) | (r5 >> 2)) * k;
    dst->g = (float)((g6 << 2) | (g6 >> 4)) * k;
    dst->b = (float)((b5 << 3) | (b5 >> 2)) * k;
}

SOFT_INLINE uint16_t soft_depth16(float rhw){
    float d = rhw * SOFT_DEPTH_SCALE;

    if (d <= 0.0f) {
        return 0;
    }
    if (d >= 65535.0f) {
        return 65535;
    }
    return (uint16_t)d;
}

SOFT_INLINE int32_t soft_floor_i(float v)
{
    int32_t i = (int32_t)v;

    return (v < (float)i) ? (i - 1) : i;
}

SOFT_INLINE void soft_vertex_interp(soft_screen_vert_t *y, const soft_screen_vert_t *x1, const soft_screen_vert_t *x2, float t){
    y->x = x1->x + (x2->x - x1->x) * t;
    y->y = x1->y + (x2->y - x1->y) * t;
    y->rhw = x1->rhw + (x2->rhw - x1->rhw) * t;
    y->r = x1->r + (x2->r - x1->r) * t;
    y->g = x1->g + (x2->g - x1->g) * t;
    y->b = x1->b + (x2->b - x1->b) * t;
}

SOFT_INLINE int soft_trapezoid_init(soft_trapezoid_t *trap, const soft_screen_vert_t *p1,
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

SOFT_INLINE void soft_trapezoid_edge_interp(const soft_trapezoid_t *trap, float y,
                                       soft_screen_vert_t *left, soft_screen_vert_t *right,
                                       float inv_s1, float inv_s2)
{
    float t1 = (y - trap->left.v1.y) * inv_s1;
    float t2 = (y - trap->right.v1.y) * inv_s2;

    soft_vertex_interp(left, &trap->left.v1, &trap->left.v2, t1);
    soft_vertex_interp(right, &trap->right.v1, &trap->right.v2, t2);
}

/*
 * 扫描线整数增量：每条 span 只在起点做一次浮点插值，之后逐像素全是整型
 * 加法与整数比较。内层不再有 VCMP/VMRS（浮点比较会阻塞 FPU 流水线）。
 */
typedef struct {
    int z, dz;
    int r, g, b, dr, dg, db;
} soft_span_t;

SOFT_INLINE void soft_span_init(soft_span_t *s, const soft_screen_vert_t *l,
                                const soft_screen_vert_t *r, float inv_width, int xs)
{
    float t = ((float)xs + 0.5f - l->x) * inv_width;
    int z = (int)((l->rhw + (r->rhw - l->rhw) * t) * SOFT_DEPTH_SCALE);

    if (z < 0) {
        z = 0;
    } else if (z > 65535) {
        z = 65535;
    }
    s->z = z;
    s->dz = (int)((r->rhw - l->rhw) * inv_width * SOFT_DEPTH_SCALE);

    s->r = (int)(l->r + (r->r - l->r) * t);
    s->g = (int)(l->g + (r->g - l->g) * t);
    s->b = (int)(l->b + (r->b - l->b) * t);
    if (s->r < 0) s->r = 0; else if (s->r > 255) s->r = 255;
    if (s->g < 0) s->g = 0; else if (s->g > 255) s->g = 255;
    if (s->b < 0) s->b = 0; else if (s->b > 255) s->b = 255;

    s->dr = (int)((r->r - l->r) * inv_width);
    s->dg = (int)((r->g - l->g) * inv_width);
    s->db = (int)((r->b - l->b) * inv_width);
}

SOFT_INLINE void soft_span_fill(uint16_t *dst, uint16_t *depth, int x0, int x1,
                                soft_span_t *s, uint8_t flags)
{
    int x;

    /* 快速路径：不透明三角形，正常深度测试与写入 */
    if ((flags & (SOFT_DRAW_ADDITIVE | SOFT_DRAW_NO_DEPTH_TEST | SOFT_DRAW_NO_DEPTH_WRITE)) == 0U) {
        for (x = x0; x <= x1; x++) {
            if (s->z >= (int)depth[x]) {
                depth[x] = (uint16_t)s->z;
                dst[x] = (uint16_t)(((s->r & 0xF8) << 8) | ((s->g & 0xFC) << 3) | (s->b >> 3));
            }
            s->z += s->dz;
            s->r += s->dr;
            s->g += s->dg;
            s->b += s->db;
        }
        return;
    }

    for (x = x0; x <= x1; x++) {
        int z = s->z;
        int ri = s->r;
        int gi = s->g;
        int bi = s->b;

        s->z += s->dz;
        s->r += s->dr;
        s->g += s->dg;
        s->b += s->db;

        if (!(flags & SOFT_DRAW_NO_DEPTH_TEST) && (z <= 0 || z < (int)depth[x])) {
            continue;
        }
        if (!(flags & SOFT_DRAW_NO_DEPTH_WRITE)) {
            depth[x] = (uint16_t)z;
        }
        if (flags & SOFT_DRAW_ADDITIVE) {
            uint16_t dc = dst[x];
            int ar = (dc >> 11) & 0x1F;
            int ag = (dc >> 5) & 0x3F;
            int ab = dc & 0x1F;

            ri += (ar << 3) | (ar >> 2);
            gi += (ag << 2) | (ag >> 4);
            bi += (ab << 3) | (ab >> 2);
        }
        if (ri < 0) ri = 0; else if (ri > 255) ri = 255;
        if (gi < 0) gi = 0; else if (gi > 255) gi = 255;
        if (bi < 0) bi = 0; else if (bi > 255) bi = 255;
        dst[x] = (uint16_t)(((ri & 0xF8) << 8) | ((gi & 0xFC) << 3) | (bi >> 3));
    }
}


/*
 * 三角形填充：一次遍历覆盖上下两个梯形。覆盖范围、端点与属性仍按
 * 参考实现的梯形切分（每段用自己的边），只是省掉一次函数进入与收尾，
 * 并且把同一三角形的行循环合并，减少固定开销。
 */
SOFT_RAMFUNC static void soft_fill_triangle(uint16_t *fb, const soft_trapezoid_t *t0, const soft_trapezoid_t *t1,
                               int ntrap)
{
    const soft_trapezoid_t *trap;
    int ti;

    for (ti = 0; ti < ntrap; ti++) {
        int y;
        int top, bottom;
        float s1, s2, inv_s1, inv_s2, yc;
        soft_screen_vert_t left, right;
        float step_lx, step_lrhw, step_lr, step_lg, step_lb;
        float step_rx, step_rrhw, step_rr, step_rg, step_rb;

        trap = (ti == 0) ? t0 : t1;
        top = (int)(trap->top + 0.5f);
        bottom = (int)(trap->bottom + 0.5f);
        if (top < 0) top = 0;
        if (bottom > SOFT_RENDER_H) bottom = SOFT_RENDER_H;
        if (top >= bottom) {
            continue;
        }
        s1 = trap->left.v2.y - trap->left.v1.y;
        s2 = trap->right.v2.y - trap->right.v1.y;
        inv_s1 = (s1 != 0.0f) ? (1.0f / s1) : 0.0f;
        inv_s2 = (s2 != 0.0f) ? (1.0f / s2) : 0.0f;

        yc = (float)top + 0.5f;
        soft_trapezoid_edge_interp(trap, yc, &left, &right, inv_s1, inv_s2);

        /*
         * 单行梯形（idle 下超过一半）：省掉全部增量初始化，
         * 直接算这一行的左右端点并填充。
         */
        if (bottom - top == 1) {
            if (right.x > left.x) {
                float inv_width = 1.0f / (right.x - left.x);
                int xs = (int)(left.x + 0.5f);
                int xe = (int)(right.x + 0.5f) - 1;

                if (xs < 0) xs = 0;
                if (xe >= SOFT_RENDER_W) xe = SOFT_RENDER_W - 1;
                if (xs <= xe) {
                    soft_span_t sp;

                    soft_span_init(&sp, &left, &right, inv_width, xs);
                    soft_span_fill(fb + top * SOFT_RENDER_W, zbuf + top * SOFT_RENDER_W,
                                   xs, xe, &sp, soft_flags);
                }
            }
            continue;
        }

        step_lx = (trap->left.v2.x - trap->left.v1.x) * inv_s1;
        step_lrhw = (trap->left.v2.rhw - trap->left.v1.rhw) * inv_s1;
        step_lr = (trap->left.v2.r - trap->left.v1.r) * inv_s1;
        step_lg = (trap->left.v2.g - trap->left.v1.g) * inv_s1;
        step_lb = (trap->left.v2.b - trap->left.v1.b) * inv_s1;

        step_rx = (trap->right.v2.x - trap->right.v1.x) * inv_s2;
        step_rrhw = (trap->right.v2.rhw - trap->right.v1.rhw) * inv_s2;
        step_rr = (trap->right.v2.r - trap->right.v1.r) * inv_s2;
        step_rg = (trap->right.v2.g - trap->right.v1.g) * inv_s2;
        step_rb = (trap->right.v2.b - trap->right.v1.b) * inv_s2;

        for (y = top; y < bottom; y++) {
            float width = right.x - left.x;

            if (width > 0.0f) {
                float inv_width = 1.0f / width;
                int xs = (int)(left.x + 0.5f);
                int xe = (int)(right.x + 0.5f) - 1;

                if (xs < 0) xs = 0;
                if (xe >= SOFT_RENDER_W) xe = SOFT_RENDER_W - 1;

                if (xs <= xe) {
                    soft_span_t sp;

                    soft_span_init(&sp, &left, &right, inv_width, xs);
                    soft_span_fill(fb + y * SOFT_RENDER_W, zbuf + y * SOFT_RENDER_W,
                                   xs, xe, &sp, soft_flags);
                }
            }
            left.x += step_lx; left.rhw += step_lrhw;
            left.r += step_lr; left.g += step_lg; left.b += step_lb;
            right.x += step_rx; right.rhw += step_rrhw;
            right.r += step_rr; right.g += step_rg; right.b += step_rb;
        }
    }
}

SOFT_RAMFUNC void soft_renderer_clear(uint16_t *fb)
{
    uint32_t *p = (uint32_t *)fb;
    uint32_t v = (uint32_t)SOFT_BG_COLOR | ((uint32_t)SOFT_BG_COLOR << 16U);
    int i;

    if (fb == NULL) {
        return;
    }
    /* 按 32 位写，一次两个像素 */
    for (i = 0; i < (SOFT_RENDER_W * SOFT_RENDER_H) / 2; i++) {
        p[i] = v;
    }
    memset(zbuf, 0, sizeof(zbuf));
}

void soft_renderer_draw(uint16_t *fb, const soft_mesh_t *mesh, float yaw)
{
    soft_draw_item_t item;

    if (fb == NULL) {
        return;
    }
    soft_renderer_begin(fb, 0, 0);

    if (mesh != NULL && mesh->verts != NULL && mesh->indices != NULL &&
        mesh->vert_count != 0U && mesh->tri_count != 0U) {
        memset(&item, 0, sizeof(item));
        item.mesh = mesh;
        item.scale = 1.0f;
        item.yaw = yaw;
        item.flags = SOFT_DRAW_SHADED;
        soft_renderer_draw_item(&item);
    }
    soft_renderer_end();
}

static uint32_t soft_face_hash(uint32_t key)
{
    uint32_t x = key * 2654435761UL + 0x9E3779B9UL;

    x ^= x >> 16;
    x *= 0x7FEB352DUL;
    x ^= x >> 15;
    x *= 0x846CA68BUL;
    x ^= x >> 16;
    return x;
}

static float soft_hash_unit(uint32_t h)
{
    return (float)(h & 0xFFFFU) * (1.0f / 65535.0f);
}

void soft_renderer_begin(uint16_t *fb, int16_t shift_x, int16_t shift_y)
{
    if (fb == NULL) {
        soft_fb = NULL;
        return;
    }

    soft_fb = fb;
    soft_shift_x = shift_x;
    soft_shift_y = shift_y;
    soft_flags = 0;
    soft_camera_init();
    soft_renderer_clear(fb);
}

void soft_renderer_end(void)
{
    soft_fb = NULL;
}

SOFT_RAMFUNC void soft_renderer_draw_item(const soft_draw_item_t *item)
{
    soft_context_t ctx;
    const soft_mesh_t *mesh;
    float crack;
    float explode;
    int use_cache;
    int cache_color;
    int fast_path;
    uint16_t tri;

    if (soft_fb == NULL || item == NULL) {
        return;
    }
    mesh = item->mesh;
    if (mesh == NULL || mesh->verts == NULL || mesh->indices == NULL) {
        return;
    }
    if (mesh->vert_count == 0U || mesh->tri_count == 0U) {
        return;
    }
    if (item->scale <= 0.0f) {
        return;
    }

    soft_context_init(&ctx, item);
    soft_flags = item->flags;
    crack = item->crack;
    explode = item->explode;


    /* 位置与 1/w 每帧只算一次；颜色仍逐面计算以保持 glow 语义 */
    use_cache = (crack <= 0.0f && explode <= 0.0f) && (mesh->vert_count <= SOFT_VCACHE_MAX);
    /* 顶点色只取决于法线，可一并缓存；glow 是逐面标量，最后在顶点色上做一次 lerp */
    cache_color = use_cache && ((item->flags & SOFT_DRAW_SHADED) != 0U);
    fast_path = use_cache;
    if (use_cache) {
        uint16_t ci;

        for (ci = 0; ci < mesh->vert_count; ci++) {
            soft_screen_vert_t q;

            if (soft_project_vertex(&ctx, &mesh->verts[ci], &q)) {
                soft_vcache[ci].x = q.x;
                soft_vcache[ci].y = q.y;
                soft_vcache[ci].rhw = q.rhw;
                if (cache_color) {
                    soft_light_vertex(&ctx, &mesh->verts[ci], &q, 0.0f);
                    soft_vcache[ci].r = q.r;
                    soft_vcache[ci].g = q.g;
                    soft_vcache[ci].b = q.b;
                }
            } else {
                soft_vcache[ci].rhw = 0.0f;
            }
        }
    }

    for (tri = 0; tri < mesh->tri_count; tri++) {
        const uint16_t *idx = &mesh->indices[(int)tri * 3];
        const soft_vert_t *v0;
        const soft_vert_t *v1;
        const soft_vert_t *v2;
        soft_screen_vert_t p[3];
        soft_trapezoid_t traps[2];
        float bx = 0.0f, by = 0.0f, bz = 0.0f;
        float face_glow = item->glow;
        float area;
        int biased;
        int k, n;


        if (idx[0] >= mesh->vert_count || idx[1] >= mesh->vert_count || idx[2] >= mesh->vert_count) {
            continue;
        }
        v0 = &mesh->verts[idx[0]];
        v1 = &mesh->verts[idx[1]];
        v2 = &mesh->verts[idx[2]];

        if (!fast_path && (crack > 0.0f || explode > 0.0f)) {
            float cx = (float)(v0->x + v1->x + v2->x) * (SOFT_INV_MODEL_SCALE / 3.0f);
            float cy = (float)(v0->y + v1->y + v2->y) * (SOFT_INV_MODEL_SCALE / 3.0f);
            float cz = (float)(v0->z + v1->z + v2->z) * (SOFT_INV_MODEL_SCALE / 3.0f);

            if (crack > 0.0f) {
                int32_t gx = soft_floor_i(cx * 7.0f);
                int32_t gy = soft_floor_i(cy * 7.0f);
                int32_t gz = soft_floor_i(cz * 7.0f);
                float fcx = ((float)gx + 0.5f) * (1.0f / 7.0f);
                float fcy = ((float)gy + 0.5f) * (1.0f / 7.0f);
                float fcz = ((float)gz + 0.5f) * (1.0f / 7.0f);
                float dx = fcx - SOFT_CRACK_ORIGIN_X;
                float dy = fcy - SOFT_CRACK_ORIGIN_Y;
                float dz = fcz - SOFT_CRACK_ORIGIN_Z;
                float len = sqrtf(dx * dx + dy * dy + dz * dz);
                float d = len * (1.0f / SOFT_CRACK_RADIUS);
                uint32_t hc = soft_face_hash((uint32_t)(gx * 374761393 + gy * 668265263 + gz * 2246822519));
                float b;

                if (d > 1.0f) {
                    d = 1.0f;
                }
                b = crack * 1.2f - d + (soft_hash_unit(hc) - 0.5f) * 0.1f;
                if (b > 0.0f) {
                    float hp = b * 0.55f;

                    if (len > 0.0001f) {
                        float push = b * (0.28f + soft_hash_unit(hc >> 16) * 0.08f) * 32767.0f / len;
                        bx += dx * push;
                        by += dy * push;
                        bz += dz * push;
                    }
                    if (hp > 1.0f) {
                        hp = 1.0f;
                    }
                    if (soft_hash_unit(hc >> 8) < hp) {
                        continue;
                    }
                    face_glow += b * 0.25f;
                } else if (b > -0.11f) {
                    face_glow += ((-b) / 0.11f) * 0.75f;
                }
            }

            if (explode > 0.0f) {
                uint32_t h2 = soft_face_hash((uint32_t)tri + 7919U);
                float len = sqrtf(cx * cx + cy * cy + cz * cz);
                float m = explode * (0.9f + soft_hash_unit(h2) * 0.9f) * 32767.0f;

                if (len > 0.0001f) {
                    float push = m / len;
                    bx += cx * push;
                    by += cy * push;
                    bz += cz * push;
                }
                if (soft_hash_unit(h2 >> 8) < explode * 1.2f) {
                    continue;
                }
                face_glow += explode;
            }
        }

        biased = (bx != 0.0f || by != 0.0f || bz != 0.0f);
        /* 顶点缓存路径下投影已是一次查表，模型空间剔除不再省下变换；
           几何绕序由后面的屏幕空间有符号面积判定，两者等价，这里直接跳过 */
        if (!(item->flags & SOFT_DRAW_NO_CULL) && !use_cache) {
            float e1x = (float)(v1->x - v0->x);
            float e1y = (float)(v1->y - v0->y);
            float e1z = (float)(v1->z - v0->z);
            float e2x = (float)(v2->x - v0->x);
            float e2y = (float)(v2->y - v0->y);
            float e2z = (float)(v2->z - v0->z);
            float nx = e1y * e2z - e1z * e2y;
            float ny = e1z * e2x - e1x * e2z;
            float nz = e1x * e2y - e1y * e2x;
            float nwx = nx * ctx.cos_yaw - ny * ctx.sin_yaw;
            float nwy = nx * ctx.sin_yaw + ny * ctx.cos_yaw;
            float px = ((float)(v0->x + v1->x + v2->x) / 3.0f + bx) * SOFT_INV_MODEL_SCALE * item->scale;
            float py = ((float)(v0->y + v1->y + v2->y) / 3.0f + by) * SOFT_INV_MODEL_SCALE * item->scale;
            float pz = ((float)(v0->z + v1->z + v2->z) / 3.0f + bz) * SOFT_INV_MODEL_SCALE * item->scale;
            float cxw = px * ctx.cos_yaw - py * ctx.sin_yaw + item->offset_x;
            float cyw = px * ctx.sin_yaw + py * ctx.cos_yaw + item->offset_y;
            float czw = pz + item->offset_z;
            float nlen = sqrtf(nwx * nwx + nwy * nwy + nz * nz);
            float dot;

            dot = nwx * (-cxw) + nwy * (-2.4f - cyw) + nz * (0.15f - czw);
            if (nlen > 0.0f && dot < -0.02f * nlen) {
                continue;
            }
        }

        if (fast_path) {
            const soft_cvert_t *c0 = &soft_vcache[idx[0]];
            const soft_cvert_t *c1 = &soft_vcache[idx[1]];
            const soft_cvert_t *c2 = &soft_vcache[idx[2]];

            if (c0->rhw == 0.0f || c1->rhw == 0.0f || c2->rhw == 0.0f) {
                continue;
            }
            p[0].x = c0->x; p[0].y = c0->y; p[0].rhw = c0->rhw;
            p[1].x = c1->x; p[1].y = c1->y; p[1].rhw = c1->rhw;
            p[2].x = c2->x; p[2].y = c2->y; p[2].rhw = c2->rhw;
        } else {
            for (k = 0; k < 3; k++) {
                const soft_vert_t *v = &mesh->verts[idx[k]];
                int ok;

                if (biased) {
                    ok = soft_project_pos(&ctx, (float)v->x + bx, (float)v->y + by, (float)v->z + bz, &p[k]);
                } else if (use_cache) {
                    const soft_cvert_t *c = &soft_vcache[idx[k]];

                    ok = (c->rhw != 0.0f);
                    if (ok) {
                        p[k].x = c->x;
                        p[k].y = c->y;
                        p[k].rhw = c->rhw;
                    }
                } else {
                    ok = soft_project_vertex(&ctx, v, &p[k]);
                }
                if (!ok) {
                    break;
                }
            }
            if (k < 3) {
                continue;
            }
        }

        /* 屏幕空间有符号面积，非负即为背面（模型按 CCW 外向缠绕） */
        area = (p[1].x - p[0].x) * (p[2].y - p[0].y) -
               (p[2].x - p[0].x) * (p[1].y - p[0].y);
        if (!(item->flags & SOFT_DRAW_NO_CULL) && area >= 0.0f) {
            continue;
        }
        /* 亚像素三角形（面积 < 0.5 px²）直接丢弃：96x96 下几乎不可见，
           但每个都要付完整的梯形建表与扫描线固定开销 */
        if (area > -1.0f) {
            continue;
        }

        if (cache_color) {
            const soft_cvert_t *c0 = &soft_vcache[idx[0]];
            const soft_cvert_t *c1 = &soft_vcache[idx[1]];
            const soft_cvert_t *c2 = &soft_vcache[idx[2]];

            p[0].r = c0->r; p[0].g = c0->g; p[0].b = c0->b;
            p[1].r = c1->r; p[1].g = c1->g; p[1].b = c1->b;
            p[2].r = c2->r; p[2].g = c2->g; p[2].b = c2->b;
            if (face_glow > 0.0f) {
                float g = face_glow > 1.0f ? 1.0f : face_glow;
                float ig = 1.0f - g;
                float gr = SOFT_GLOW_R * g;
                float gg = SOFT_GLOW_G * g;
                float gb = SOFT_GLOW_B * g;
                int j;

                for (j = 0; j < 3; j++) {
                    p[j].r = p[j].r * ig + gr;
                    p[j].g = p[j].g * ig + gg;
                    p[j].b = p[j].b * ig + gb;
                }
            }
        } else if (item->flags & SOFT_DRAW_SHADED) {
            soft_light_vertex(&ctx, v0, &p[0], face_glow);
            soft_light_vertex(&ctx, v1, &p[1], face_glow);
            soft_light_vertex(&ctx, v2, &p[2], face_glow);
        } else {
            soft_flat_vertex(item, &p[0]);
            soft_flat_vertex(item, &p[1]);
            soft_flat_vertex(item, &p[2]);
        }

        n = soft_trapezoid_init(traps, &p[0], &p[1], &p[2]);

        if (n > 0) {
            soft_fill_triangle(soft_fb, &traps[0], &traps[1], n);
        }
    }
}

static void soft_add_pixel(uint16_t *fb, int x, int y, int r, int g, int b)
{
    uint16_t dc;
    int dr, dg, db;

    if (x < 0 || x >= SOFT_RENDER_W || y < 0 || y >= SOFT_RENDER_H) {
        return;
    }
    dc = fb[y * SOFT_RENDER_W + x];
    dr = ((dc >> 11) & 0x1F);
    dg = ((dc >> 5) & 0x3F);
    db = (dc & 0x1F);

    r += (dr << 3) | (dr >> 2);
    g += (dg << 2) | (dg >> 4);
    b += (db << 3) | (db >> 2);
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    fb[y * SOFT_RENDER_W + x] = (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

void soft_renderer_draw_points(const soft_point_t *points, uint16_t count)
{
    uint16_t i;

    if (soft_fb == NULL || points == NULL) {
        return;
    }

    for (i = 0; i < count; i++) {
        const soft_point_t *pt = &points[i];
        soft_vec4_t in, clip;
        float rhw;
        float sx, sy;
        int cx, cy;
        int r5, g6, b5;
        int r, g, b;
        int ox, oy;

        if (pt->size == 0U) {
            continue;
        }
        in.x = pt->x;
        in.y = pt->y;
        in.z = pt->z;
        in.w = 1.0f;
        soft_matrix_apply(&clip, &in, &soft_view_proj);
        if (soft_check_cvv(&clip) != 0) {
            continue;
        }

        rhw = 1.0f / clip.w;
        sx = (clip.x * rhw + 1.0f) * ((float)SOFT_RENDER_W * 0.5f) + (float)soft_shift_x;
        sy = (1.0f - clip.y * rhw) * ((float)SOFT_RENDER_H * 0.5f) + (float)soft_shift_y;
        cx = (int)(sx + 0.5f);
        cy = (int)(sy + 0.5f);
        if (cx < 0 || cx >= SOFT_RENDER_W || cy < 0 || cy >= SOFT_RENDER_H) {
            continue;
        }
        if (soft_depth16(rhw) < zbuf[cy * SOFT_RENDER_W + cx]) {
            continue;
        }

        r5 = (pt->color >> 11) & 0x1F;
        g6 = (pt->color >> 5) & 0x3F;
        b5 = pt->color & 0x1F;
        r = (r5 << 3) | (r5 >> 2);
        g = (g6 << 2) | (g6 >> 4);
        b = (b5 << 3) | (b5 >> 2);

        for (oy = 0; oy < pt->size; oy++) {
            for (ox = 0; ox < pt->size; ox++) {
                soft_add_pixel(soft_fb, cx + ox, cy + oy, r, g, b);
            }
        }
    }
}

void soft_renderer_fill(uint16_t *fb, uint16_t color, uint8_t alpha)
{
    int i;
    int r, g, b;

    if (fb == NULL || alpha == 0U) {
        return;
    }

    r = ((color >> 11) & 0x1F);
    g = ((color >> 5) & 0x3F);
    b = (color & 0x1F);
    r = (r << 3) | (r >> 2);
    g = (g << 2) | (g >> 4);
    b = (b << 3) | (b >> 2);

    for (i = 0; i < SOFT_RENDER_W * SOFT_RENDER_H; i++) {
        uint16_t dc = fb[i];
        int dr = (dc >> 11) & 0x1F;
        int dg = (dc >> 5) & 0x3F;
        int db = dc & 0x1F;
        int rr, gg, bb;

        dr = (dr << 3) | (dr >> 2);
        dg = (dg << 2) | (dg >> 4);
        db = (db << 3) | (db >> 2);
        rr = dr + (r - dr) * (int)alpha / 255;
        gg = dg + (g - dg) * (int)alpha / 255;
        bb = db + (b - db) * (int)alpha / 255;
        fb[i] = (uint16_t)(((rr & 0xF8) << 8) | ((gg & 0xFC) << 3) | (bb >> 3));
    }
}
