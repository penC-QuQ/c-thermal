#include "about.h"
#include "card_list.h"
#include "ui_theme.h"
#include "i18n.h"
#include "settings_page.h"
#include "task_sd.h"
#include "status_bar.h"
#include "menu.h"
#include "bezier3.h"
#include "version.h"
#include "soft_renderer.h"
#include "lv_port_disp.h"
#include "bocchi_model.h"
#include <stdio.h>
#include <math.h>
#include <string.h>

/* task_lvgl 里测得的 LVGL 任务耗时（tick 精度），用于自适应 3D 定时器周期 */
extern volatile uint32_t g_lvgl_handler_start_ms;
extern volatile uint32_t g_lvgl_handler_ms;

static void layer_delete_event_cb(lv_event_t *e);
static void back_btn_event_cb(lv_event_t *e);
static void anim_y_cb(void *var, int32_t v);
static void about_3d_timer_cb(lv_timer_t *t);
static void about_hero_clicked_cb(lv_event_t *e);
static void about_anim_start(void);

#define ABOUT_3D_PERIOD_MS     17
#define ABOUT_3D_PHASE_REF_MS  33
#define ABOUT_3D_PHASE_STEP    0.023f

#define ABOUT_ANIM_TOTAL_MS    3400U
#define ABOUT_ANIM_T_CHARGE    650U
#define ABOUT_ANIM_T_SPIN      1150U
#define ABOUT_ANIM_T_CRACK     1900U
#define ABOUT_ANIM_T_BURST     2200U
#define ABOUT_ANIM_T_EXPLODE   2450U

#define ABOUT_CORE_RINGS       5
#define ABOUT_CORE_SEGS        10
#define ABOUT_RAY_COUNT        24
#define ABOUT_RING_SEGS        24
#define ABOUT_PARTICLE_COUNT   48

#define ABOUT_ANIM_IDLE        0U
#define ABOUT_ANIM_PLAYING     1U

typedef struct {
    float x, y, z;
    float vx, vy, vz;
    float life;
    float max_life;
    uint16_t color;
    uint8_t size;
} about_particle_t;

static lv_obj_t *layer;
static lv_group_t *layer_group;
static lv_timer_t *about_3d_timer;
static lv_obj_t *about_3d_canvas;
static float about_3d_phase;
static uint32_t about_3d_period;
__attribute__((aligned(4))) static uint16_t about_3d_fb[SOFT_RENDER_W * SOFT_RENDER_H];

static uint8_t about_anim_state;
static uint32_t about_anim_start_tick;
static uint32_t about_anim_last_tick;
static uint8_t about_anim_stage;
static float about_anim_yaw;
static uint32_t about_rand_state;
static about_particle_t about_particles[ABOUT_PARTICLE_COUNT];
static soft_point_t about_points[ABOUT_PARTICLE_COUNT];

static soft_vert_t about_core_verts[(ABOUT_CORE_RINGS + 1) * ABOUT_CORE_SEGS];
static uint16_t about_core_indices[ABOUT_CORE_RINGS * ABOUT_CORE_SEGS * 6];
static soft_mesh_t about_core_mesh;

static soft_vert_t about_ray_verts[ABOUT_RAY_COUNT * 4];
static uint16_t about_ray_indices[ABOUT_RAY_COUNT * 6];
static soft_mesh_t about_ray_mesh;

static soft_vert_t about_ring_verts[ABOUT_RING_SEGS * 2];
static uint16_t about_ring_indices[ABOUT_RING_SEGS * 6];
static soft_mesh_t about_ring_mesh;

static bool about_mesh_inited;

static void about_set_vert(soft_vert_t *v, float x, float y, float z, uint16_t color)
{
    float q;

    q = x * 32767.0f;
    if (q > 32767.0f) q = 32767.0f;
    if (q < -32767.0f) q = -32767.0f;
    v->x = (int16_t)q;

    q = y * 32767.0f;
    if (q > 32767.0f) q = 32767.0f;
    if (q < -32767.0f) q = -32767.0f;
    v->y = (int16_t)q;

    q = z * 32767.0f;
    if (q > 32767.0f) q = 32767.0f;
    if (q < -32767.0f) q = -32767.0f;
    v->z = (int16_t)q;

    v->nx = 0;
    v->ny = 0;
    v->nz = 127;
    v->color = color;
}

static void about_meshes_init(void)
{
    int i, j;
    uint16_t *idx;

    if (about_mesh_inited) {
        return;
    }

    idx = about_core_indices;
    for (i = 0; i <= ABOUT_CORE_RINGS; i++) {
        float lat = -1.5707963f + 3.1415926f * (float)i / (float)ABOUT_CORE_RINGS;
        float cl = cosf(lat);
        float sl = sinf(lat);

        for (j = 0; j < ABOUT_CORE_SEGS; j++) {
            float lon = 6.2831853f * (float)j / (float)ABOUT_CORE_SEGS;
            float x = cl * cosf(lon);
            float y = cl * sinf(lon);
            soft_vert_t *v = &about_core_verts[i * ABOUT_CORE_SEGS + j];

            v->x = (int16_t)(x * 32767.0f);
            v->y = (int16_t)(y * 32767.0f);
            v->z = (int16_t)(sl * 32767.0f);
            v->nx = (int8_t)(x * 127.0f);
            v->ny = (int8_t)(y * 127.0f);
            v->nz = (int8_t)(sl * 127.0f);
            v->color = 0xFFFFU;
        }
    }
    for (i = 0; i < ABOUT_CORE_RINGS; i++) {
        for (j = 0; j < ABOUT_CORE_SEGS; j++) {
            uint16_t a = (uint16_t)(i * ABOUT_CORE_SEGS + j);
            uint16_t b = (uint16_t)(i * ABOUT_CORE_SEGS + (j + 1) % ABOUT_CORE_SEGS);
            uint16_t c = (uint16_t)((i + 1) * ABOUT_CORE_SEGS + j);
            uint16_t d = (uint16_t)((i + 1) * ABOUT_CORE_SEGS + (j + 1) % ABOUT_CORE_SEGS);

            *idx++ = a;
            *idx++ = c;
            *idx++ = b;
            *idx++ = b;
            *idx++ = c;
            *idx++ = d;
        }
    }
    about_core_mesh.verts = about_core_verts;
    about_core_mesh.vert_count = (uint16_t)(sizeof(about_core_verts) / sizeof(about_core_verts[0]));
    about_core_mesh.indices = about_core_indices;
    about_core_mesh.tri_count = (uint16_t)(sizeof(about_core_indices) / sizeof(about_core_indices[0]) / 3);

    idx = about_ray_indices;
    for (i = 0; i < ABOUT_RAY_COUNT; i++) {
        float t = ((float)i + 0.5f) / (float)ABOUT_RAY_COUNT;
        float dz = 1.0f - 2.0f * t;
        float rr = sqrtf(1.0f - dz * dz);
        float ang = (float)i * 2.3999632f;
        float dx = rr * cosf(ang);
        float dy = rr * sinf(ang);
        float sx, sy, sz;
        float side_len = sqrtf(dx * dx + dz * dz);
        soft_vert_t *v = &about_ray_verts[i * 4];

        if (side_len < 0.2f) {
            sx = 1.0f;
            sy = 0.0f;
            sz = 0.0f;
        } else {
            sx = -dz / side_len;
            sy = 0.0f;
            sz = dx / side_len;
        }
        about_set_vert(&v[0], dx * 0.12f + sx * 0.020f, dy * 0.12f + sy * 0.020f, dz * 0.12f + sz * 0.020f, 0xFFBFU);
        about_set_vert(&v[1], dx * 0.12f - sx * 0.020f, dy * 0.12f - sy * 0.020f, dz * 0.12f - sz * 0.020f, 0xFFBFU);
        about_set_vert(&v[2], dx + sx * 0.004f, dy + sy * 0.004f, dz + sz * 0.004f, 0xFFBFU);
        about_set_vert(&v[3], dx - sx * 0.004f, dy - sy * 0.004f, dz - sz * 0.004f, 0xFFBFU);

        *idx++ = (uint16_t)(i * 4 + 0);
        *idx++ = (uint16_t)(i * 4 + 1);
        *idx++ = (uint16_t)(i * 4 + 2);
        *idx++ = (uint16_t)(i * 4 + 1);
        *idx++ = (uint16_t)(i * 4 + 3);
        *idx++ = (uint16_t)(i * 4 + 2);
    }
    about_ray_mesh.verts = about_ray_verts;
    about_ray_mesh.vert_count = (uint16_t)(sizeof(about_ray_verts) / sizeof(about_ray_verts[0]));
    about_ray_mesh.indices = about_ray_indices;
    about_ray_mesh.tri_count = (uint16_t)(sizeof(about_ray_indices) / sizeof(about_ray_indices[0]) / 3);

    idx = about_ring_indices;
    for (i = 0; i < ABOUT_RING_SEGS; i++) {
        float a0 = 6.2831853f * (float)i / (float)ABOUT_RING_SEGS;
        uint16_t i0 = (uint16_t)(i * 2);
        uint16_t i1 = (uint16_t)(i * 2 + 1);
        uint16_t n0 = (uint16_t)(((i + 1) % ABOUT_RING_SEGS) * 2);
        uint16_t n1 = (uint16_t)(((i + 1) % ABOUT_RING_SEGS) * 2 + 1);

        about_set_vert(&about_ring_verts[i0], 0.90f * cosf(a0), 0.0f, 0.90f * sinf(a0), 0xFF1EU);
        about_set_vert(&about_ring_verts[i1], 1.00f * cosf(a0), 0.0f, 1.00f * sinf(a0), 0xFF1EU);

        *idx++ = i0;
        *idx++ = i1;
        *idx++ = n1;
        *idx++ = i0;
        *idx++ = n1;
        *idx++ = n0;
    }
    about_ring_mesh.verts = about_ring_verts;
    about_ring_mesh.vert_count = (uint16_t)(sizeof(about_ring_verts) / sizeof(about_ring_verts[0]));
    about_ring_mesh.indices = about_ring_indices;
    about_ring_mesh.tri_count = (uint16_t)(sizeof(about_ring_indices) / sizeof(about_ring_indices[0]) / 3);

    about_mesh_inited = true;
}


static uint32_t about_rand_u32(void)
{
    uint32_t x = about_rand_state;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    about_rand_state = x;
    return x;
}

static float about_rand_unit(void)
{
    return (float)(about_rand_u32() >> 8) * (1.0f / 16777216.0f);
}

static float about_rand_range(float lo, float hi)
{
    return lo + (hi - lo) * about_rand_unit();
}

static float about_smooth(float t)
{
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

static void about_particles_reset(void)
{
    memset(about_particles, 0, sizeof(about_particles));
}

static void about_particles_spawn(int count, float speed_lo, float speed_hi)
{
    static const uint16_t palette[4] = { 0xFD59U, 0xFF92U, 0xA79FU, 0xFFFFU };
    int i;

    for (i = 0; i < ABOUT_PARTICLE_COUNT && count > 0; i++) {
        about_particle_t *p = &about_particles[i];
        float u, ang, r, dx, dy, dz, sp;

        if (p->life > 0.0f) {
            continue;
        }
        u = about_rand_range(-1.0f, 1.0f);
        ang = about_rand_range(0.0f, 6.2831853f);
        r = sqrtf(1.0f - u * u);
        dx = r * cosf(ang);
        dy = r * sinf(ang);
        dz = u;
        sp = about_rand_range(speed_lo, speed_hi);

        p->x = dx * 0.42f;
        p->y = dy * 0.42f;
        p->z = 0.06f + dz * 0.42f;
        p->vx = dx * sp - dy * 0.30f;
        p->vy = dy * sp + dx * 0.30f;
        p->vz = dz * sp + 0.25f;
        p->max_life = about_rand_range(0.5f, 1.0f);
        p->life = p->max_life;
        p->size = (about_rand_u32() & 1U) ? 2U : 1U;
        p->color = palette[about_rand_u32() & 3U];
        count--;
    }
}

static void about_particles_update(float dt)
{
    int i;

    for (i = 0; i < ABOUT_PARTICLE_COUNT; i++) {
        about_particle_t *p = &about_particles[i];

        if (p->life <= 0.0f) {
            continue;
        }
        p->life -= dt;
        if (p->life <= 0.0f) {
            p->life = 0.0f;
            continue;
        }
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        p->z += p->vz * dt;
        p->vz -= 0.6f * dt;
    }
}

static uint16_t about_particles_build(void)
{
    uint16_t n = 0;
    int i;

    for (i = 0; i < ABOUT_PARTICLE_COUNT; i++) {
        const about_particle_t *p = &about_particles[i];
        float fade;
        int r5, g6, b5;

        if (p->life <= 0.0f) {
            continue;
        }
        fade = p->life / p->max_life;
        if (fade > 1.0f) {
            fade = 1.0f;
        }
        r5 = (int)((float)((p->color >> 11) & 0x1F) * fade);
        g6 = (int)((float)((p->color >> 5) & 0x3F) * fade);
        b5 = (int)((float)(p->color & 0x1F) * fade);

        about_points[n].x = p->x;
        about_points[n].y = p->y;
        about_points[n].z = p->z;
        about_points[n].color = (uint16_t)((r5 << 11) | (g6 << 5) | b5);
        about_points[n].size = p->size;
        n++;
    }
    return n;
}

static uint8_t about_anim_stage_of(uint32_t elapsed)
{
    if (elapsed < ABOUT_ANIM_T_CHARGE) return 0;
    if (elapsed < ABOUT_ANIM_T_SPIN) return 1;
    if (elapsed < ABOUT_ANIM_T_CRACK) return 2;
    if (elapsed < ABOUT_ANIM_T_BURST) return 3;
    if (elapsed < ABOUT_ANIM_T_EXPLODE) return 4;
    return 5;
}

static void about_anim_stage_enter(uint8_t stage)
{
    switch (stage) {
    case 2:
        about_particles_reset();
        break;
    case 3:
        about_particles_spawn(12, 0.9f, 1.7f);
        break;
    case 4:
        about_particles_spawn(24, 1.3f, 2.4f);
        break;
    case 5:
        about_particles_spawn(12, 0.5f, 1.2f);
        break;
    default:
        break;
    }
}

static void about_anim_render(uint32_t elapsed, uint32_t dt_ms, uint8_t stage)
{
    static const float core_scales[3] = { 0.38f, 0.23f, 0.12f };
    static const float core_intens[3] = { 0.20f, 0.38f, 0.75f };
    static const uint16_t core_colors[3] = { 0xFF9FU, 0xFFBFU, 0xFFDFU };
    soft_draw_item_t item;
    float dt = (float)dt_ms * 0.001f;
    float yaw = about_anim_yaw;
    float crack = 0.0f;
    float explode = 0.0f;
    float glow = 0.0f;
    float shell_scale = 1.0f;
    float core = 0.0f;
    float ray_scale = 0.3f;
    float ray_inten = 0.0f;
    float ring_scale = 0.0f;
    float ring_inten = 0.0f;
    float shake = 0.0f;
    float t, u;
    uint16_t point_count;
    int16_t sx, sy;
    int i;

    if (stage == 0) {
        t = (float)elapsed / (float)ABOUT_ANIM_T_CHARGE;        shake = 0.5f + 3.0f * t;
        yaw = about_anim_yaw + 0.06f * sinf((float)elapsed * 0.05f) * t;
        glow = 0.1f * t * t;
    } else if (stage == 1) {
        u = (float)(elapsed - ABOUT_ANIM_T_CHARGE) / (float)(ABOUT_ANIM_T_SPIN - ABOUT_ANIM_T_CHARGE);
        about_anim_yaw += 9.7f * sinf(3.1415926f * u) * dt;
        yaw = about_anim_yaw;
        crack = 0.08f * u * u;
        glow = 0.1f;
        shake = 3.0f - 1.5f * u;
    } else if (stage == 2) {
        float target;

        u = (float)(elapsed - ABOUT_ANIM_T_SPIN) / (float)(ABOUT_ANIM_T_CRACK - ABOUT_ANIM_T_SPIN);
        target = floorf(about_anim_yaw / 6.2831853f + 0.5f) * 6.2831853f;
        about_anim_yaw += (target - about_anim_yaw) * 0.16f;
        yaw = about_anim_yaw;
        crack = 0.08f + 0.47f * u;
        core = 0.2f + 0.6f * u;
        ray_scale = 0.3f + 0.4f * u;
        ray_inten = 0.35f * u;
        glow = 0.1f + 0.08f * u;
        shake = 1.5f + 1.0f * u;
    } else if (stage == 3) {
        u = (float)(elapsed - ABOUT_ANIM_T_CRACK) / (float)(ABOUT_ANIM_T_BURST - ABOUT_ANIM_T_CRACK);
        crack = 0.55f + 0.30f * u;
        core = 0.8f + 0.2f * u;
        ray_scale = 0.7f + 0.5f * u;
        ray_inten = 0.35f + 0.40f * u;
        glow = 0.18f + 0.42f * u;
        shake = 2.5f;
    } else if (stage == 4) {
        u = (float)(elapsed - ABOUT_ANIM_T_BURST) / (float)(ABOUT_ANIM_T_EXPLODE - ABOUT_ANIM_T_BURST);
        explode = powf(u, 0.7f);
        crack = 0.85f;
        glow = 0.6f + 0.4f * u;
        core = 1.0f - 0.55f * u;
        ray_scale = 1.2f + 0.1f * u;
        ray_inten = 0.75f - 0.40f * u;
        ring_scale = 0.2f + 1.2f * about_smooth(u);
        ring_inten = 0.85f * (1.0f - 0.7f * u);
        shake = 3.5f * (1.0f - u);
    } else {
        u = (float)(elapsed - ABOUT_ANIM_T_EXPLODE) / (float)(ABOUT_ANIM_TOTAL_MS - ABOUT_ANIM_T_EXPLODE);
        shell_scale = 0.25f + 0.75f * (1.0f - powf(1.0f - u, 3.0f)) +
                      0.06f * sinf(3.1415926f * u) * (1.0f - u);
        yaw = -0.7f * (1.0f - about_smooth(u));
        glow = 1.0f - about_smooth(u * 1.4f > 1.0f ? 1.0f : u * 1.4f);
        core = 0.45f * (1.0f - about_smooth(u * 2.0f > 1.0f ? 1.0f : u * 2.0f));
        ray_scale = 1.3f + 0.3f * u;
        ray_inten = 0.35f * (1.0f - u);
        ring_scale = 0.6f + 0.9f * u;
        ring_inten = 0.45f * (1.0f - u);
    }

    if (stage == 2) {
        about_particles_spawn(1, 0.35f, 0.8f);
    } else if (stage == 3) {
        about_particles_spawn(2, 0.8f, 1.6f);
    }
    about_particles_update(dt);

    sx = (int16_t)(shake * sinf((float)elapsed * 0.09f));
    sy = (int16_t)(shake * 0.7f * cosf((float)elapsed * 0.12f));

    soft_renderer_begin(about_3d_fb, sx, sy);

    memset(&item, 0, sizeof(item));
    item.mesh = &bocchi_mesh;
    item.scale = shell_scale;
    item.yaw = yaw;
    item.crack = crack;
    item.explode = explode;
    item.glow = glow;
    item.flags = SOFT_DRAW_SHADED;
    soft_renderer_draw_item(&item);

    if (core > 0.01f) {
        for (i = 0; i < 3; i++) {
            memset(&item, 0, sizeof(item));
            item.mesh = &about_core_mesh;
            item.scale = core_scales[i];
            item.offset_y = 0.05f;
            item.offset_z = 0.06f;
            item.flat_color = core_colors[i];
            item.flat_intensity = core_intens[i] * core;
            item.flags = SOFT_DRAW_ADDITIVE | SOFT_DRAW_NO_CULL | SOFT_DRAW_NO_DEPTH_WRITE;
            soft_renderer_draw_item(&item);
        }
    }

    if (ray_inten > 0.01f) {
        memset(&item, 0, sizeof(item));
        item.mesh = &about_ray_mesh;
        item.scale = ray_scale;
        item.offset_z = 0.06f;
        item.flat_color = 0xFF7EU;
        item.flat_intensity = ray_inten;
        item.flags = SOFT_DRAW_ADDITIVE | SOFT_DRAW_NO_CULL | SOFT_DRAW_NO_DEPTH_WRITE;
        soft_renderer_draw_item(&item);
    }

    if (ring_inten > 0.01f) {
        memset(&item, 0, sizeof(item));
        item.mesh = &about_ring_mesh;
        item.scale = ring_scale;
        item.offset_z = 0.04f;
        item.flat_color = 0xFF1EU;
        item.flat_intensity = ring_inten;
        item.flags = SOFT_DRAW_ADDITIVE | SOFT_DRAW_NO_CULL | SOFT_DRAW_NO_DEPTH_WRITE;
        soft_renderer_draw_item(&item);
    }

    point_count = about_particles_build();
    if (point_count > 0U) {
        soft_renderer_draw_points(about_points, point_count);
    }

    if (elapsed >= ABOUT_ANIM_T_BURST && elapsed < ABOUT_ANIM_T_BURST + 300U) {
        float fu = (float)(elapsed - ABOUT_ANIM_T_BURST) / 300.0f;
        float a = fu < 0.17f ? 1.0f : 1.0f - (fu - 0.17f) / 0.83f;

        if (a < 0.0f) a = 0.0f;
        a = a * a;
        soft_renderer_fill(about_3d_fb, 0xFF9FU, (uint8_t)(a * 255.0f));
    }

    soft_renderer_end();
}

static void about_anim_start(void)
{
    about_meshes_init();
    about_anim_state = ABOUT_ANIM_PLAYING;
    about_anim_start_tick = lv_tick_get();
    about_anim_last_tick = about_anim_start_tick;
    about_anim_stage = 0xFFU;
    about_anim_yaw = 0.55f * sinf(about_3d_phase);
    about_rand_state = 0x9E3779B9U;
    about_particles_reset();
}

/* 顶部 hero 卡片：左侧标题/版本/作者，右侧 96x96 软件渲染头像 */
static void create_about_hero(lv_obj_t *parent){
    lv_obj_t *hero;
    lv_obj_t *info;
    lv_obj_t *label;
    lv_obj_t *frame;
    char buffer[16];

    hero = lv_obj_create(parent);
    lv_obj_set_size(hero, LV_PCT(92), 120);
    lv_obj_set_style_radius(hero, UI_RADIUS_CARD, 0);
    lv_obj_set_style_bg_color(hero, lv_color_hex(UI_COLOR_SURFACE), 0);
    lv_obj_set_style_bg_opa(hero, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(hero, 0, 0);
    lv_obj_set_style_shadow_width(hero, 0, 0);
    lv_obj_set_style_pad_hor(hero, 12, 0);
    lv_obj_set_style_pad_ver(hero, 8, 0);
    lv_obj_remove_flag(hero, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(hero, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hero, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    info = lv_obj_create(hero);
    lv_obj_remove_style_all(info);
    lv_obj_remove_flag(info, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(info, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_flex_flow(info, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(info, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(info, 2, 0);

    label = lv_label_create(info);
    lv_label_set_text(label, "C-thermal");
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT), 0);

    snprintf(buffer, sizeof(buffer), "v%u.%u.%u",
             (unsigned)C_THERMAL_VERSION_MAJOR, (unsigned)C_THERMAL_VERSION_MINOR,
             (unsigned)C_THERMAL_VERSION_PATCH);
    label = lv_label_create(info);
    lv_label_set_text(label, buffer);
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT_2), 0);

    label = lv_label_create(info);
    lv_label_set_text(label, "penC_QuQ");
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT_2), 0);

    frame = lv_obj_create(hero);
    lv_obj_set_size(frame, 104, 104);
    lv_obj_set_style_radius(frame, 16, 0);
    lv_obj_set_style_bg_color(frame, lv_color_hex(UI_COLOR_SURFACE_2), 0);
    lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(frame, 0, 0);
    lv_obj_set_style_shadow_width(frame, 0, 0);
    lv_obj_set_style_pad_all(frame, 4, 0);
    lv_obj_set_style_clip_corner(frame, false, 0);
    lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(frame, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_outline_width(frame, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(frame, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_bg_color(frame, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_FOCUSED);
    lv_obj_set_style_bg_color(frame, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_bg_opa(frame, UI_ACCENT_FOCUS_OPA, LV_STATE_FOCUSED);
    lv_obj_set_style_bg_opa(frame, UI_ACCENT_FOCUS_OPA, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_border_width(frame, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(frame, 2, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_border_color(frame, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(frame, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_border_opa(frame, LV_OPA_COVER, LV_STATE_FOCUSED);
    lv_obj_set_style_border_opa(frame, LV_OPA_COVER, LV_STATE_FOCUS_KEY);
    lv_obj_add_event_cb(frame, about_hero_clicked_cb, LV_EVENT_CLICKED, NULL);
    lv_group_add_obj(layer_group, frame);

    about_3d_canvas = lv_canvas_create(frame);
    lv_obj_set_style_radius(about_3d_canvas, 0, 0);
    lv_obj_set_style_border_width(about_3d_canvas, 0, 0);
    lv_obj_set_style_pad_all(about_3d_canvas, 0, 0);
    lv_canvas_set_buffer(about_3d_canvas, about_3d_fb, SOFT_RENDER_W, SOFT_RENDER_H, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_align(about_3d_canvas, LV_ALIGN_CENTER);

    soft_renderer_draw(about_3d_fb, &bocchi_mesh, 0.0f);
    lv_obj_invalidate(about_3d_canvas);

    about_3d_phase = 0.0f;
    about_3d_period = ABOUT_3D_PERIOD_MS;
    about_3d_timer = lv_timer_create(about_3d_timer_cb, ABOUT_3D_PERIOD_MS, NULL);
}

void create_about()
{
    lv_obj_t *root;
    lv_obj_t *card;
    char buffer[40];

    if (about_3d_timer != NULL) {
        lv_timer_delete(about_3d_timer);
        about_3d_timer = NULL;
    }
    about_3d_canvas = NULL;
    about_3d_phase = 0.0f;
    about_3d_period = ABOUT_3D_PERIOD_MS;
    about_anim_state = ABOUT_ANIM_IDLE;
    about_anim_stage = 0xFFU;
    about_anim_last_tick = lv_tick_get();
    about_particles_reset();
    about_meshes_init();

    layer = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(layer, lv_color_hex(UI_COLOR_BG), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(layer, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_add_event_cb(layer, layer_delete_event_cb, LV_EVENT_DELETE, NULL);

    layer_group = lv_group_create();
    lv_group_set_default(layer_group);
    extern lv_indev_t * indev;
    lv_indev_set_group(indev, layer_group);

    root = lv_obj_create(layer);
    lv_obj_set_size(root, lv_pct(100), lv_pct(100));
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_bg_color(root, lv_color_hex(UI_COLOR_BG), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(root, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_radius(root, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_hor(root, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(root, 4, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(root, 12, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(root, 4, LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(root, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_snap_y(root, LV_SCROLL_SNAP_NONE);

    create_page_header(root, i18n_get(I18N_STR_SETTINGS_ABOUT), NULL, back_btn_event_cb);
    create_about_hero(root);

    create_section_header(root, i18n_get(I18N_STR_ABOUT_SEC_DEVICE));
    card = create_card(root);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_MODEL), "C-thermal", LIST_ITEM_MODE_PLAIN, NULL);

    snprintf(buffer, sizeof(buffer), "v%u.%u.%u",
             (unsigned)C_THERMAL_VERSION_MAJOR, (unsigned)C_THERMAL_VERSION_MINOR,
             (unsigned)C_THERMAL_VERSION_PATCH);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_FIRMWARE), buffer, LIST_ITEM_MODE_PLAIN, NULL);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_BUILD), __DATE__ " " __TIME__, LIST_ITEM_MODE_PLAIN, NULL);

    uint32_t uid0 = *(volatile uint32_t *)0x1FFFF7E8;
    uint32_t uid1 = *(volatile uint32_t *)0x1FFFF7EC;
    uint32_t uid2 = *(volatile uint32_t *)0x1FFFF7F0;
    snprintf(buffer, sizeof(buffer), "%08lX%08lX%08lX",
             (unsigned long)uid0, (unsigned long)uid1, (unsigned long)uid2);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_UID), buffer, LIST_ITEM_MODE_PLAIN, NULL);

    create_section_header(root, i18n_get(I18N_STR_ABOUT_SEC_HARDWARE));
    card = create_card(root);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_MCU), "AT32F435RGT7", LIST_ITEM_MODE_PLAIN, NULL);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_CLOCK), "288 MHz", LIST_ITEM_MODE_PLAIN, NULL);

    uint32_t flash_kb = *(volatile uint16_t *)0x1FFFF7E0;
    snprintf(buffer, sizeof(buffer), "%lu KB", (unsigned long)flash_kb);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_FLASH), buffer, LIST_ITEM_MODE_PLAIN, NULL);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_DISPLAY), "320 x 240", LIST_ITEM_MODE_PLAIN, NULL);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_SENSOR), "MLX90640", LIST_ITEM_MODE_PLAIN, NULL);

    if (task_sd_is_mounted()) {
        uint64_t cap = task_sd_get_capacity();
        uint32_t mb = (uint32_t)(cap / (1024ULL * 1024ULL));
        if (mb >= 1024U) {
            snprintf(buffer, sizeof(buffer), "%lu.%lu GB",
                     (unsigned long)(mb / 1024U),
                     (unsigned long)((mb % 1024U) * 10U / 1024U));
        } else if (mb > 0U) {
            snprintf(buffer, sizeof(buffer), "%lu MB", (unsigned long)mb);
        } else {
            snprintf(buffer, sizeof(buffer), "--");
        }
        create_list_item(card, i18n_get(I18N_STR_ABOUT_SD_CARD), buffer, LIST_ITEM_MODE_PLAIN, NULL);
    } else {
        create_list_item(card, i18n_get(I18N_STR_ABOUT_SD_CARD), i18n_get(I18N_STR_ABOUT_NOT_MOUNTED), LIST_ITEM_MODE_PLAIN, NULL);
    }

    create_section_header(root, i18n_get(I18N_STR_ABOUT_SEC_PROJECT));
    card = create_card(root);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_AUTHOR), "penC_QuQ", LIST_ITEM_MODE_PLAIN, NULL);

    create_section_header(root, i18n_get(I18N_STR_ABOUT_SEC_STACK));
    card = create_card(root);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_GUI), "LVGL 9.2.2", LIST_ITEM_MODE_PLAIN, NULL);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_RTOS), "FreeRTOS 11.2.0", LIST_ITEM_MODE_PLAIN, NULL);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_USB), "CherryUSB 1.6.0", LIST_ITEM_MODE_PLAIN, NULL);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_FS), "FatFS R0.16", LIST_ITEM_MODE_PLAIN, NULL);

    list_item_sync_focus_view(layer_group);

    /* 菜单收起过程中切页：状态栏留给收起收尾统一同步，避免顶层菜单瞬间消失 */
    if (!menu_is_closing()) {
        status_bar_set_visible(false);
    }

    lv_obj_set_y(layer, -240);
    lv_screen_load_anim(layer, LV_SCR_LOAD_ANIM_NONE, 0, 0, true);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, layer);
    lv_anim_set_values(&a, -240, 0);
    lv_anim_set_duration(&a, 500);
    anim_path_bezier3_create(&a, 0, 1024, 0, 1024);
    lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a, anim_y_cb);
    lv_anim_start(&a);

}

static void layer_delete_event_cb(lv_event_t *e) {
    (void)e;
    if (about_3d_timer) {
        lv_timer_delete(about_3d_timer);
        about_3d_timer = NULL;
    }
    about_3d_canvas = NULL;
    about_3d_phase = 0;
    about_anim_state = ABOUT_ANIM_IDLE;
    about_anim_stage = 0xFFU;
    about_particles_reset();
    lv_group_delete(layer_group);
}

static void about_3d_timer_cb(lv_timer_t *t)
{
    uint32_t now = lv_tick_get();
    uint32_t dt = lv_tick_elaps(about_anim_last_tick);
    uint32_t period;
    float dt_scale;

    if (dt > 100U) {
        dt = 100U;
    }
    about_anim_last_tick = now;

    if (about_anim_state == ABOUT_ANIM_PLAYING) {
        uint32_t elapsed = now - about_anim_start_tick;

        if (elapsed >= ABOUT_ANIM_TOTAL_MS) {
            about_anim_state = ABOUT_ANIM_IDLE;
            about_3d_phase = 0.0f;
            soft_renderer_draw(about_3d_fb, &bocchi_mesh, 0.0f);
        } else {
            uint8_t stage = about_anim_stage_of(elapsed);

            if (stage != about_anim_stage) {
                about_anim_stage = stage;
                about_anim_stage_enter(stage);
            }
            about_anim_render(elapsed, dt, stage);
        }
    } else {
        dt_scale = (float)dt / (float)ABOUT_3D_PHASE_REF_MS;
        about_3d_phase += ABOUT_3D_PHASE_STEP * dt_scale;
        soft_renderer_draw(about_3d_fb, &bocchi_mesh, 0.55f * sinf(about_3d_phase));
    }

    /* 状态栏常驻 lv_layer_top()，多出来的子对象才是对话框/下拉遮罩；
       有模态时让 LVGL 自己画，避免直接刷屏把弹窗盖掉 */
    if (about_3d_canvas != NULL &&
        lv_obj_get_screen(about_3d_canvas) == lv_screen_active() &&
        lv_obj_get_child_count(lv_layer_top()) <= 1U) {
        /* 画布滚出可视区或被父容器裁剪时不能直接刷屏，否则残影会盖住列表；
           此时跳过即可，画面冻结等重新完整可见再续刷 */
        lv_area_t a;
        lv_area_t parent_a;
        lv_area_t screen_a;

        lv_obj_get_coords(about_3d_canvas, &a);
        lv_obj_get_coords(lv_obj_get_parent(about_3d_canvas), &parent_a);
        lv_obj_get_coords(lv_screen_active(), &screen_a);
        if (a.x1 >= parent_a.x1 && a.x2 <= parent_a.x2 &&
            a.y1 >= parent_a.y1 && a.y2 <= parent_a.y2 &&
            a.x1 >= screen_a.x1 && a.x2 <= screen_a.x2 &&
            a.y1 >= screen_a.y1 && a.y2 <= screen_a.y2) {
            /* 直接 DMA 到屏幕，绕过 LVGL 逐像素合成：96x96 画布合成要 9ms，
               而 DMA 只要 4ms 且完全在后台跑 */
            disp_blit_direct(a.x1, a.y1, a.x2, a.y2, about_3d_fb);
        }
    }

    /* 周期必须覆盖「整个 LVGL 任务」耗时（渲染 + 重绘 + 刷屏），否则
       lv_timer_handler 返回 0，低优先级任务被饿死。取上一轮完整耗时与本次
       已耗时中较大者，加 2ms 余量；下限 16ms 即 60fps 上限 */
    {
        uint32_t elapsed_ms = lv_tick_elaps(g_lvgl_handler_start_ms);
        uint32_t base_ms = g_lvgl_handler_ms > elapsed_ms ? g_lvgl_handler_ms : elapsed_ms;

        period = base_ms + 2U;
    }
    if (period < 16U) {
        period = 16U;
    }
    if (period != about_3d_period) {
        about_3d_period = period;
        lv_timer_set_period(t, period);
    }
}

static void about_hero_clicked_cb(lv_event_t *e)
{
    (void)e;
    if (about_anim_state != ABOUT_ANIM_IDLE) {
        return;
    }
    about_anim_start();
}

static void back_btn_event_cb(lv_event_t *e)
{
    (void)e;
    create_settings();
}

static void anim_y_cb(void *var, int32_t v)
{
    lv_obj_set_y(var, v);
}
