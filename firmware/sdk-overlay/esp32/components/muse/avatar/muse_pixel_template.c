// Copyright (c) Meta Platforms, Inc. and affiliates.

/*
 * Firmware idle-cycle TEMPLATE (238.4 s master cycle).
 * Derived from the Oct 18 merged renderer (mapupu-merged/
 * muse_pixel_merged.c): same timeline, choreography, stands, songs,
 * signs and scenes — the character is data now (cycle_char.h), not code.
 * Mapupu is one character (char_mapupu_cycle.c); the girl is another
 * (char_girl_cycle.c). With Mapupu selected this file must render
 * pixel-identical to the shipped firmware cycle.
 */

#include "muse_pixel.h"
#include "cycle_char.h"
#include "rig_cycle.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_attr.h"   /* EXT_RAM_BSS_ATTR */
#else
#define EXT_RAM_BSS_ATTR
#endif

#define W MUSE_PX_W
#define H MUSE_PX_H
#define TAU 6.2831853f

/* ---------------------------------------------------------------------------
 * Palette
 * ------------------------------------------------------------------------- */

/* Palette role enum lives in cycle_char.h now (it is the character
 * interface). The FIXED[] table below is gone: the character carries its
 * own palette (cycle_char_t.palette). */
static const cycle_char_t *CH;
void cycle_set_character(const cycle_char_t *ch) { CH = ch; }
const cycle_char_t *cycle_character(void) { return CH; }

/* Figure renderer: 0 = procedural SDF avatar (default, the shipped
 * cycle), 1 = Rig2 capture warp (rig_cycle.c). Set by the harness;
 * the SDF path is untouched by the Rig2 branch. */
static int s_fig_rig2;
void cycle_set_figure_renderer(int rig2) { s_fig_rig2 = rig2; }
int cycle_figure_renderer(void) { return s_fig_rig2; }

typedef struct {
    float r, g, b;
} rgb_t;

/* Per-mode glow ramp (bright -> deep) and accent. */
typedef struct {
    uint32_t f[4];
    uint32_t acc;
} scheme_t;

static const scheme_t SCHEMES[MUSE_MODE_COUNT] = {
    [MUSE_MODE_BOOT]      = { { 0xffffff, 0xcfe0ff, 0x8fa8ff, 0x5a5fe0 }, 0xa9c0ff },
    [MUSE_MODE_IDLE]      = { { 0xf4e8ff, 0xc7a4ff, 0x9a6bff, 0x5b3fd9 }, 0xa77dff },
    [MUSE_MODE_LISTENING] = { { 0xe8faff, 0x8fdcff, 0x3fa2ff, 0x2a5bd7 }, 0x5cb8ff },
    [MUSE_MODE_THINKING]  = { { 0xffe6ff, 0xff9cf0, 0xd35bff, 0x7a2bd9 }, 0xe07bff },
    [MUSE_MODE_SPEAKING]  = { { 0xeafff4, 0x9ff5cf, 0x3fd9a0, 0x1f9a7a }, 0x6ff0bf },
    [MUSE_MODE_ERROR]     = { { 0xffd6d6, 0xff6b6b, 0xc7304a, 0x6b1a3a }, 0xff5c5c },
    [MUSE_MODE_OFF]       = { { 0xd8d4ff, 0x8f86d9, 0x5a4fb0, 0x2e2870 }, 0x7c72d0 },
};

/* No FIXED[] here any more: the character's palette (CH->palette)
 * replaces it. Mapupu's table is in char_mapupu_cycle.c, verbatim. */

static rgb_t s_scheme[5];      /* live, blended: f0..f3, acc */
static bool s_scheme_init;
static uint16_t s_pal[C_COUNT];
static uint16_t s_pal_dim[C_COUNT];

/* Step 0d heap fix: these four 128x80 buffers were 40,960 B of
 * internal .bss (map: s_fb/s_mask/tmp/tmp_mask 10,240 B each),
 * starving Wi-Fi/BLE/I2S DMA. PSRAM, like rig_cycle_engine's. */
static uint8_t s_fb[W * H] EXT_RAM_BSS_ATTR;
static uint8_t s_mask[W * H] EXT_RAM_BSS_ATTR;

static const uint8_t BAYER4[4][4] = {
    { 0, 8, 2, 10 },
    { 12, 4, 14, 6 },
    { 3, 11, 1, 9 },
    { 15, 7, 13, 5 },
};

/*
 * The per-pixel work is fixed point (Q12: ONE = 1.0), with tables for the
 * powers and roots: chips without an FPU (ESP32-C6) emulate float in
 * software, which made a frame take 250 ms. At 64 px the quantisation is
 * invisible.
 */
#define Q 12
#define ONE (1 << Q)
#define QF(v) ((int32_t)((v) * ONE))
#define POW_LUT_N 256
#define POW_LUT_MAX_Q QF(1.2f)          /* body_field() bails out beyond this */
#define SQRT_LUT_N 1024                 /* indexed by x >> 2 */
static int16_t s_pow_dome[POW_LUT_N + 1];   /* |u|^2.7 */
static int16_t s_pow_base[POW_LUT_N + 1];   /* |u|^3.6 */
static int16_t s_sqrt[SQRT_LUT_N + 1];

static void init_luts(void)
{
    for (int i = 0; i <= POW_LUT_N; i++) {
        float u = (float)i * POW_LUT_MAX_Q / POW_LUT_N / ONE;
        s_pow_dome[i] = (int16_t)(powf(u, 2.7f) * ONE);
        s_pow_base[i] = (int16_t)(powf(u, 3.6f) * ONE);
    }
    for (int i = 0; i <= SQRT_LUT_N; i++) {
        s_sqrt[i] = (int16_t)(sqrtf((float)i / SQRT_LUT_N) * ONE);
    }
}

/* a in [0, POW_LUT_MAX_Q] */
static inline int32_t pow_q(const int16_t *lut, int32_t a)
{
    return lut[(a * (POW_LUT_N * 65536 / POW_LUT_MAX_Q)) >> 16];
}

/* sqrt of x in [0, ONE] */
static inline int32_t sqrt_q(int32_t x)
{
    return s_sqrt[x >> 2];
}

static inline int32_t bayer_q(int x, int y)
{
    return BAYER4[y & 3][x & 3] * (ONE / 16) + ONE / 32;
}

static inline float bayer(int x, int y)
{
    return (BAYER4[y & 3][x & 3] + 0.5f) / 16.0f;
}

static inline rgb_t hex_rgb(uint32_t c)
{
    return (rgb_t){ (float)((c >> 16) & 0xff), (float)((c >> 8) & 0xff), (float)(c & 0xff) };
}

static inline rgb_t mix(rgb_t a, rgb_t b, float t)
{
    return (rgb_t){ a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
}

static inline rgb_t scale_rgb(rgb_t a, float k)
{
    return (rgb_t){ a.r * k, a.g * k, a.b * k };
}

static inline uint16_t to565(rgb_t c)
{
    int r = (int)(c.r + 0.5f), g = (int)(c.g + 0.5f), b = (int)(c.b + 0.5f);
    r = r < 0 ? 0 : (r > 255 ? 255 : r);
    g = g < 0 ? 0 : (g > 255 ? 255 : g);
    b = b < 0 ? 0 : (b > 255 ? 255 : b);
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

uint32_t cycle_pixel_accent(muse_mode_t mode)
{
    return SCHEMES[mode < MUSE_MODE_COUNT ? mode : MUSE_MODE_IDLE].acc;
}

static int s_scene_pal;   /* 0 = wide cycle, 1 = MARIO scene, 2 = SLUG scene */

static void update_palette(const scheme_t *target, float dt)
{
    rgb_t tgt[5];
    for (int i = 0; i < 4; i++) {
        tgt[i] = hex_rgb(target->f[i]);
    }
    tgt[4] = hex_rgb(target->acc);

    float k = s_scheme_init ? 1.0f - expf(-dt * 7.0f) : 1.0f;
    for (int i = 0; i < 5; i++) {
        s_scheme[i] = mix(s_scheme[i], tgt[i], k);
    }
    s_scheme_init = true;

    rgb_t pal[C_COUNT];
    for (int i = 0; i < C_COUNT; i++) {
        pal[i] = hex_rgb(CH->palette[i]);
    }
    if (s_scene_pal == 1) {   /* MARIO scene colours */
        pal[C_TONGUE] = hex_rgb(0xffc800);
        pal[C_HEART] = hex_rgb(0xc84c0c);
    } else if (s_scene_pal == 2) {   /* SLUG scene colours */
        pal[C_TONGUE] = hex_rgb(0xffd23e);
        pal[C_HEART] = hex_rgb(0xe8641c);
    }
    if (s_scene_pal != 0) {
        /* Scene worlds share figure indices: the tank hull (C_BD), its
         * highlight (C_BH), sandbags and the Mario sky (C_BL) stay
         * Mapupu blue whatever the character's suit is. C_BM stays the
         * character's — the mini sprite's body is 'B' = C_BM (her red
         * dress). The figure is safe under this override because
         * scene_flat characters use only C_BM/C_BD in their fur while
         * a scene plays (see fur()); Mapupu's blues ARE the override. */
        pal[C_BD] = hex_rgb(0x2b4fa4);
        pal[C_BL] = hex_rgb(0x5b84dd);
        pal[C_BH] = hex_rgb(0x93b5f2);
    }
    rgb_t acc = s_scheme[4];
    pal[C_G0] = s_scheme[0];
    pal[C_G1] = s_scheme[1];
    pal[C_G2] = s_scheme[2];
    pal[C_G3] = s_scheme[3];
    pal[C_ACC] = acc;
    pal[C_RIM] = mix(pal[C_BL], acc, 0.45f);
    pal[C_AURA1] = scale_rgb(acc, 0.16f);
    pal[C_AURA2] = scale_rgb(acc, 0.34f);
    pal[C_SPK] = mix(acc, pal[C_WHITE], 0.45f);

    for (int i = 0; i < C_COUNT; i++) {
        s_pal[i] = to565(pal[i]);
        /* The block edge shade gives the enlarged pixels a faint grid texture. */
        s_pal_dim[i] = to565(scale_rgb(pal[i], 0.72f));
    }
}

/* ---------------------------------------------------------------------------
 * Primitive helpers
 * ------------------------------------------------------------------------- */

static inline void px(int x, int y, uint8_t c)
{
    if ((unsigned)x < W && (unsigned)y < H) {
        s_fb[y * W + x] = c;
    }
}

static inline uint8_t get_px(int x, int y)
{
    if ((unsigned)x < W && (unsigned)y < H) {
        return s_fb[y * W + x];
    }
    return C_BG;
}

static inline int iround(float v)
{
    return (int)floorf(v + 0.5f);
}

static inline float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float fracf(float v)
{
    return v - floorf(v);
}

/* Cheap deterministic pseudo-random for idle behaviour. */
static uint32_t s_rng = 0x9e3779b9u;
static float frand(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return (float)(s_rng & 0xffffff) / (float)0x1000000;
}

/* Draw a small bitmap given as rows of '.'/'#'/'o' characters. */
static void stamp(const char *const *rows, int nrows, int x0, int y0, uint8_t fill, uint8_t alt)
{
    for (int r = 0; r < nrows; r++) {
        for (int c = 0; rows[r][c]; c++) {
            char ch = rows[r][c];
            if (ch == '#') {
                px(x0 + c, y0 + r, fill);
            } else if (ch == 'o') {
                px(x0 + c, y0 + r, alt);
            }
        }
    }
}

/* ---------------------------------------------------------------------------
 * Idle behaviour: blinking and gaze
 * ------------------------------------------------------------------------- */

typedef struct {
    float next_blink;
    float blink_start;
    float next_gaze;
    float gx, gy;          /* current gaze, -1..1 */
    float tgx, tgy;        /* target gaze */
    float last_t;
} eyes_t;

static eyes_t s_eyes = { .next_blink = 1.5f, .blink_start = -10, .next_gaze = 1.0f };

static float eyes_update(const muse_pose_t *p, float dt)
{
    eyes_t *e = &s_eyes;

    if (p->t >= e->next_blink) {
        e->blink_start = p->t;
        /* Occasionally double-blink. */
        e->next_blink = p->t + (frand() < 0.2f ? 0.28f : 2.2f + frand() * 3.0f);
    }

    if (p->t >= e->next_gaze) {
        e->next_gaze = p->t + 1.2f + frand() * 2.4f;
        if (frand() < 0.35f) {
            e->tgx = 0;
            e->tgy = 0;
        } else {
            e->tgx = frand() * 2 - 1;
            e->tgy = (frand() * 2 - 1) * 0.6f;
        }
    }

    float tgx = e->tgx, tgy = e->tgy;
    switch (p->mode) {
    case MUSE_MODE_IDLE:
        /* the owner: in idle the wandering gaze travels too far; keep the eyes
         * near centre (40% of the usual target range). */
        tgx *= 0.4f;
        tgy *= 0.4f;
        break;
    case MUSE_MODE_LISTENING:
        tgx = 0;
        tgy = 0.1f;
        break;
    case MUSE_MODE_THINKING:
        tgx = 0.75f * sinf(p->mode_t * 1.3f) + 0.25f;
        tgy = -0.85f;
        break;
    case MUSE_MODE_SPEAKING:
        tgx *= 0.3f;
        tgy = 0;
        break;
    default:
        break;
    }
    float k = 1.0f - expf(-dt * 14.0f);
    e->gx += (tgx - e->gx) * k;
    e->gy += (tgy - e->gy) * k;

    /* Blink curve: 0 = open, 1 = shut. */
    float bt = (p->t - e->blink_start) / 0.16f;
    if (bt < 0 || bt > 1) {
        return 0;
    }
    return 1.0f - fabsf(bt * 2 - 1);
}

/* ---------------------------------------------------------------------------
 * Scene layers
 * ------------------------------------------------------------------------- */

static void draw_aura(float cx, float cy, float radius, float strength)
{
    int x0 = (int)(cx - radius - 1), x1 = (int)(cx + radius + 1);
    int y0 = (int)(cy - radius - 1), y1 = (int)(cy + radius + 1);
    /* Distances in 1/16 px; the root of d2 / r2 comes from the table. */
    int32_t cx16 = (int32_t)(cx * 16), r2 = (int32_t)(radius * radius * 256);
    int32_t to_idx = (int32_t)((float)SQRT_LUT_N * 65536 / r2);
    int32_t str = QF(strength);
    for (int y = y0; y <= y1; y++) {
        int32_t dy = (int32_t)((y + 0.5f - cy) * 1.1f * 16);
        int32_t dy2 = dy * dy;
        if (dy2 >= r2) {
            continue;
        }
        for (int x = x0; x <= x1; x++) {
            int32_t dx = x * 16 + 8 - cx16;
            int32_t d2 = dx * dx + dy2;
            if (d2 >= r2) {
                continue;
            }
            int32_t i = ((ONE - s_sqrt[(d2 * to_idx) >> 16]) * str) >> Q;
            int32_t b = bayer_q(x, y);
            if (i > QF(0.55f) + ((b * QF(0.35f)) >> Q)) {
                px(x, y, C_AURA2);
            } else if (i > (b * QF(0.9f)) >> Q) {
                px(x, y, C_AURA1);
            }
        }
    }
}

/* Expanding dotted rings (listening / speaking). */
static void draw_rings(float cx, float cy, float t, float level, float speed)
{
    for (int k = 0; k < 2; k++) {
        float ph = fracf(t * speed + k * 0.5f);
        float r = 20 + ph * 11;
        float fade = (1 - ph) * (0.35f + level);
        int n = (int)(r * 2.2f);
        for (int i = 0; i < n; i++) {
            float a = i * TAU / n;
            int x = iround(cx + cosf(a) * r);
            int y = iround(cy + sinf(a) * r * 0.92f);
            if (get_px(x, y) == C_BG || get_px(x, y) == C_AURA1) {
                if (bayer(x, y) < fade) {
                    px(x, y, fade > 0.6f ? C_ACC : C_AURA2);
                }
            }
        }
    }
}

static void draw_shadow(float cx, float y, float half_w)
{
    for (int row = 0; row < 3; row++) {
        float hw = half_w * (row == 1 ? 1.0f : 0.72f);
        for (int x = iround(cx - hw); x <= iround(cx + hw); x++) {
            float edge = fabsf(x + 0.5f - cx) / hw;
            if (bayer(x, (int)y + row) > edge * 0.8f) {
                px(x, (int)y + row, C_SHADOW);
            }
        }
    }
}

/* Stable per-position hash (0..65535) so fur tufts don't shimmer as the avatar moves. */
static inline int32_t hash16(int x, int y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (int32_t)((h ^ (h >> 16)) & 0xffff);
}

/*
 * The avatar: Mapupu's blue bunny hood — a tall rounded hood with two long
 * ears on top and a smooth cream face panel, big blue eyes, rosy cheeks,
 * stubby arms and two little feet.
 */
typedef struct {
    float cx, cy;   /* body centre */
    float a, b;     /* half width, half height */
    float fx, fy;   /* face panel centre */
    float fa, fb;   /* face panel half extents */
} avatar_t;

/* Per-row parts of the body and face fields, in Q12. */
typedef struct {
    int32_t v;          /* body: normalised y */
    int32_t inv_a;      /* 1 / half width at this row */
    const int16_t *lut;
    bool body;          /* |v| inside the table */
    int32_t v_pow;      /* |v|^n */
    int32_t fv, fv4;    /* face: normalised y, and its 4th power */
} row_t;

static inline void row_setup(const avatar_t *j, float y, row_t *r)
{
    float v = (y - j->cy) / j->b;
    float a = j->a * (1 + 0.07f * clampf(v, -1, 1));   /* widens a touch at the base */
    r->v = QF(v);
    r->inv_a = QF(1.0f / a);
    r->lut = v < 0 ? s_pow_dome : s_pow_base;
    r->body = abs(r->v) <= POW_LUT_MAX_Q;
    r->v_pow = r->body ? pow_q(r->lut, abs(r->v)) : 0;
    float fv = clampf((y - j->fy) / j->fb, -8, 8);
    r->fv = QF(fv);
    r->fv4 = QF(fminf(fv * fv * fv * fv, 16));
}

/* Superellipse field for the body: round dome on top, squarer bottom. */
static inline int32_t body_field(const row_t *r, int32_t dx, int32_t *ux)
{
    int32_t u = (dx * r->inv_a) >> Q;
    *ux = u;
    if (!r->body || abs(u) > POW_LUT_MAX_Q) {
        return 2 * ONE;
    }
    return pow_q(r->lut, abs(u)) + r->v_pow;
}

/* Fur tone from a surface normal, with vertical streaks for texture. */
static uint8_t fur(int32_t nx, int32_t ny, int x, int y, int ox, int oy)
{
    int32_t r2 = (nx * nx + ny * ny) >> Q;
    int32_t nz = r2 >= ONE ? 0 : sqrt_q(ONE - r2);
    int32_t l = (-QF(0.40f) * nx - QF(0.50f) * ny + QF(0.76f) * nz) >> Q;
    int32_t b = bayer_q(x, y);
    int rx = x - ox, ry = y - oy;
    int32_t streak = (hash16(rx, (ry + (rx & 1) * 2) / 3) >> 4) - ONE / 2;
    int32_t lv = l + (((b - ONE / 2) * QF(0.2f)) >> Q) + ((streak * QF(0.22f)) >> Q);
    if (s_scene_pal != 0 && CH->scene_flat) {
        /* In scenes the palette override keeps the Mario sky (C_BL)
         * and the tank (C_BD/C_BH) Mapupu blue, so the figure's fur
         * must use no scene-shared tone here: 2-tone fur, mid red
         * (C_BM) and dark maroon (C_MOUTH — the mouth colour, unused
         * by any scene art). C_BD is the tank hull in scenes, so it
         * would turn the dress's shadow side blue (caught in v4).
         * The dress stays red; the shading just loses its light end
         * while a scene plays. Mapupu (scene_flat=false) is untouched. */
        return lv > QF(0.28f) ? C_BM : C_MOUTH;
    }
    if (r2 > QF(0.86f) && ((nx * QF(0.6f) + ny * QF(0.8f)) >> Q) > QF(0.72f) && b < QF(0.4f)) {
        return C_RIM;
    }
    return lv > QF(0.95f) ? C_BH : lv > QF(0.62f) ? C_BL : lv > QF(0.28f) ? C_BM : C_BD;
}

typedef struct {
    float x, y;
    float angle;    /* radians; positive tips the bottom outward to the right */
} limb_t;

/* A limb ellipse, set up for Q12 hit tests. */
typedef struct {
    int32_t x, y, c, s, inv_rx, inv_ry, r;
} limb_q_t;

static void limb_setup(const limb_t *l, float rx, float ry, limb_q_t *q)
{
    q->x = QF(l->x);
    q->y = QF(l->y);
    q->c = QF(cosf(l->angle));
    q->s = QF(sinf(l->angle));
    q->inv_rx = QF(1.0f / rx);
    q->inv_ry = QF(1.0f / ry);
    q->r = QF(rx > ry ? rx : ry);
}

static inline bool in_limb(const limb_q_t *l, int32_t x, int32_t y, int32_t *lx, int32_t *ly)
{
    int32_t dx = x - l->x, dy = y - l->y;
    if (abs(dx) > l->r || abs(dy) > l->r) {
        return false;
    }
    int32_t u = ((((dx * l->c) >> Q) + ((dy * l->s) >> Q)) * l->inv_rx) >> Q;
    int32_t v = ((((dy * l->c) >> Q) - ((dx * l->s) >> Q)) * l->inv_ry) >> Q;
    *lx = u;
    *ly = v;
    return u * u + v * v <= ONE * ONE;
}

enum { M_NONE, M_BODY, M_ARM, M_FOOT, M_FACE, M_EAR };

static void draw_avatar(const avatar_t *j, const limb_t arms[2], const limb_t feet[2])
{
    memset(s_mask, 0, sizeof(s_mask));
    limb_q_t arm_q[2], foot_q[2];
    for (int i = 0; i < 2; i++) {
        limb_setup(&arms[i], 2.9f, 5.2f, &arm_q[i]);
        limb_setup(&feet[i], 4.4f, 2.6f, &foot_q[i]);
    }
    /* Head top, behind the hood: Mapupu's long ears (tall thin
     * ellipses, tips leaning slightly outward), or the girl's bob back
     * hair — ONE wide shallow cap behind the whole head, so it reads
     * as a continuous bob, not two horns (two side ellipses read as
     * ears — caught on the first girl render, 2026-12-06). Both
     * entries are the same cap; the loop tests both. They ride the
     * hood (placed from its centre and top), so bob, squash and hop
     * move them too. Masked M_EAR either way, so spins, dissolves and
     * the cowboy-hat skip treat hair exactly like ears. */
    limb_q_t ear_q[2];
    {
        const bool bob = CH->head == HEAD_BOB;
        const limb_t ears[2] = {
            { bob ? j->cx : j->cx - j->a * 0.48f, j->cy - j->b + (bob ? 4.0f : -4.5f), bob ? 0.0f : -0.12f },
            { bob ? j->cx : j->cx + j->a * 0.48f, j->cy - j->b + (bob ? 4.0f : -4.5f), bob ? 0.0f :  0.12f },
        };
        for (int i = 0; i < 2; i++) {
            limb_setup(&ears[i], bob ? j->a * 1.02f : 3.4f, bob ? j->b * 0.35f : 8.5f, &ear_q[i]);
        }
    }
    /* Only rows/columns that can hold the avatar are shaded. */
    int x0 = (int)(j->cx - j->a * 1.1f - 8), x1 = (int)(j->cx + j->a * 1.1f + 8);
    int y0 = (int)(j->cy - j->b - 16), y1 = (int)(j->cy + j->b + 5);
    x0 = x0 < 0 ? 0 : x0;
    y0 = y0 < 0 ? 0 : y0;
    x1 = x1 >= W ? W - 1 : x1;
    y1 = y1 >= H ? H - 1 : y1;
    int ox = iround(j->cx), oy = iround(j->cy);
    int32_t cx = QF(j->cx), fcx = QF(j->fx), inv_fa = QF(1.0f / j->fa);

    for (int y = y0; y <= y1; y++) {
        row_t row;
        row_setup(j, y + 0.5f, &row);
        int32_t fy = y * ONE + ONE / 2;
        for (int x = x0; x <= x1; x++) {
            int32_t fx = x * ONE + ONE / 2;
            int32_t lx, ly;

            /* Ears sit behind the hood: record the hit here; the arm,
             * body and foot painting below overwrites the overlap. */
            bool ear = false;
            int32_t elx = 0, ely = 0;
            for (int e = 0; e < 2 && !ear; e++) {
                if (in_limb(&ear_q[e], fx, fy, &elx, &ely)) {
                    ear = true;
                }
            }

            /* Arms sit in front of the body. */
            bool arm = false;
            for (int a = 0; a < 2 && !arm; a++) {
                if (in_limb(&arm_q[a], fx, fy, &lx, &ly)) {
                    s_mask[y * W + x] = M_ARM;
                    int32_t nx = ((lx * QF(0.85f)) >> Q) + (a ? QF(0.25f) : -QF(0.25f));
                    px(x, y, fur(nx, (ly * QF(0.8f)) >> Q, x, y, ox, oy));
                    arm = true;
                }
            }
            if (arm) {
                continue;
            }

            int32_t ux, uy = row.v;
            int32_t v = body_field(&row, fx - cx, &ux);
            /* Fuzzy silhouette: tufts poke in and out along the edge. */
            int32_t tuft = ((hash16(x - ox, y - oy) - 32768) * QF(0.16f)) >> 16;
            if (v <= ONE + tuft) {
                int32_t fu = ((fx - fcx) * inv_fa) >> Q;
                fu = fu > 3 * ONE ? 3 * ONE : fu < -3 * ONE ? -3 * ONE : fu;
                int32_t fu2 = (fu * fu) >> Q;
                int32_t ff = ((fu2 * fu2) >> Q) + row.fv4;
                int32_t b = bayer_q(x, y);
                if (ff <= ONE) {
                    /* Bob bangs: the top sliver of the face panel is
                     * hair, straight across (fv depends only on y).
                     * fv < -0.85 keeps the brows (fv ~ -0.6) clear. */
                    if (CH->head == HEAD_BOB && row.fv < -QF(0.85f)) {
                        s_mask[y * W + x] = M_EAR;
                        px(x, y, C_SHADOW);
                        continue;
                    }
                    s_mask[y * W + x] = M_FACE;
                    int32_t fv = row.fv, fv1 = fv + QF(0.15f);
                    uint8_t c = C_SKIN;
                    if (fv < -QF(0.55f) && b < ((-fv - QF(0.45f)) * QF(1.8f)) >> Q) {
                        c = C_SKIND;   /* the hood shades the top of the face */
                    } else if (((fu2 * QF(1.4f)) >> Q) + ((fv1 * fv1) >> Q) < QF(0.32f) && b < QF(0.55f)) {
                        c = C_SKINL;
                    } else if (fv > QF(0.75f) && b < QF(0.4f)) {
                        c = C_SKIND;
                    }
                    px(x, y, c);
                } else {
                    /* Bob hair around the face: the hood forehead above
                     * the face panel, and side locks framing the face
                     * down to the chin. fv is Q12, fu is Q12. */
                    if (CH->head == HEAD_BOB) {
                        int32_t afu = fu < 0 ? -fu : fu;
                        if ((row.fv < -ONE && afu < QF(1.5f)) ||
                            (afu >= ONE && afu < QF(1.7f) && row.fv < QF(1.3f))) {
                            s_mask[y * W + x] = M_EAR;
                            px(x, y, C_SHADOW);
                            continue;
                        }
                    }
                    s_mask[y * W + x] = M_BODY;
                    /* Fur darkens where it tucks around the face. */
                    if (ff < QF(1.75f) && (ff < QF(1.3f) || b < ((QF(1.75f) - ff) * QF(1.4f)) >> Q)) {
                        /* C_BD is the tank hull in scenes: for a
                         * scene_flat character there it would paint
                         * the chin shadow blue — use dark maroon. */
                        uint8_t tuck = (s_scene_pal != 0 && CH->scene_flat) ? C_MOUTH : C_BD;
                        px(x, y, ff < QF(1.3f) ? C_OUT2 : tuck);
                    } else {
                        px(x, y, fur((ux * QF(0.95f)) >> Q, (uy * QF(0.95f)) >> Q, x, y, ox, oy));
                    }
                }
                continue;
            }

            for (int f = 0; f < 2; f++) {
                if (in_limb(&foot_q[f], fx, fy, &lx, &ly)) {
                    s_mask[y * W + x] = M_FOOT;
                    px(x, y, CH->head == HEAD_BOB ? C_SHADOW
                             : ly < -QF(0.2f) ? C_BM : C_BD);
                    break;
                }
            }

            if (ear) {
                s_mask[y * W + x] = M_EAR;
                if (CH->head == HEAD_BOB) {
                    px(x, y, C_SHADOW);   /* bob back hair: solid near-black */
                } else if (abs(elx) < QF(0.42f) && ely > -QF(0.72f) && ely < QF(0.55f)) {
                    px(x, y, C_BD);   /* inner ear: deep blue */
                } else {
                    px(x, y, fur((elx * QF(0.85f)) >> Q, (ely * QF(0.8f)) >> Q, x, y, ox, oy));
                }
            }
        }
    }

    /* Hard outline on the silhouette, and seams where parts overlap. */
    static const int8_t N4[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint8_t m = s_mask[y * W + x];
            if (m == M_NONE || m == M_FACE) {
                continue;
            }
            for (int k = 0; k < 4; k++) {
                int xx = x + N4[k][0], yy = y + N4[k][1];
                uint8_t n = ((unsigned)xx < W && (unsigned)yy < H) ? s_mask[yy * W + xx] : M_NONE;
                if (n == M_NONE || (m == M_ARM && (n == M_BODY || n == M_FACE)) || (m == M_BODY && n == M_FOOT)) {
                    px(x, y, C_OUT);
                    break;
                }
            }
        }
    }
}

typedef enum {
    EYES_NORMAL,
    EYES_WIDE,
    EYES_HAPPY,
    EYES_X,
    EYES_BLUE,   /* the first draft's big blue iris eyes, kept for thinking */
} eye_style_t;

/* Small dark bead eyes, the stock renderer's size (the owner's preference). */
static void draw_eye(float ex, float ey, float openness, eye_style_t style, float gx, float gy)
{
    int cx = iround(ex + gx * 0.8f), cy = iround(ey + gy * 0.7f);

    if (style == EYES_HAPPY) {
        static const char *const HAPPY[] = { ".##.", "#..#" };
        stamp(HAPPY, 2, iround(ex) - 2, iround(ey), C_IRIS, C_IRIS);
        return;
    }
    if (style == EYES_X) {
        static const char *const XS[] = { "#..#", ".##.", ".##.", "#..#" };
        stamp(XS, 4, iround(ex) - 2, iround(ey) - 1, C_IRIS, C_IRIS);
        return;
    }
    if (openness < 0.3f) {
        static const char *const SHUT[] = { "#..#", ".##." };
        stamp(SHUT, 2, iround(ex) - 2, iround(ey) + 1, C_IRIS, C_IRIS);
        return;
    }

    if (style == EYES_BLUE) {
        /* Big blue iris with a dark pupil and one shine (first draft). */
        static const char *const IRIS[] = { ".###.", "#####", "#####", "#####", "#####", ".###." };
        int n = 6;
        int skip = iround((1 - openness) * (n - 1));
        stamp(IRIS + skip, n - skip, cx - 2, cy - 3 + skip, C_IRISB, C_IRISB);
        if (skip == 0) {
            static const char *const PUPIL[] = { "o##", "###", "###", "###" };
            stamp(PUPIL, 4, cx - 1, cy - 1, C_IRIS, C_SHINE);
        }
        return;
    }

    static const char *const BEAD[] = { ".##.", "#o##", "####", ".##." };
    static const char *const BIG[] = { ".##.", "#o##", "#o##", "####", ".##." };
    const char *const *rows = style == EYES_WIDE ? BIG : BEAD;
    int n = style == EYES_WIDE ? 5 : 4;
    /* Lids close from the top: skip the upper rows as openness drops. */
    int skip = iround((1 - openness) * (n - 1));
    stamp(rows + skip, n - skip, cx - 2, cy - 2 + skip, C_IRIS, skip ? C_IRIS : C_SHINE);
}

static void draw_blush(int x, int y, float strength)
{
    static const char *const CHEEK[] = { ".##.", "####", ".##." };
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < 4; i++) {
            if (CHEEK[j][i] != '#') {
                continue;
            }
            float b = bayer(x + i, y + j);
            if (b < strength) {
                px(x - 2 + i, y + j, (j == 1 && b < strength * 0.5f) ? C_BLUSHD : C_BLUSH);
            }
        }
    }
}

typedef enum {
    MOUTH_SMILE,
    MOUTH_O,
    MOUTH_HMM,
    MOUTH_TALK,
    MOUTH_GRIN,
    MOUTH_FLAT,
} mouth_t;

static void draw_mouth(int x, int y, mouth_t m, float open)
{
    switch (m) {
    case MOUTH_SMILE: {
        /* Plain open smile (the owner asked for the fang pixel removed). */
        static const char *const S[] = { ".###.", "#####", ".###." };
        stamp(S, 3, x - 2, y, C_MOUTH, C_MOUTH);
        break;
    }
    case MOUTH_O: {
        static const char *const S[] = { ".##.", "#oo#", ".##." };
        stamp(S, 3, x - 2, y - 1, C_MOUTH, C_TONGUE);
        break;
    }
    case MOUTH_HMM: {
        static const char *const S[] = { "..#", "##." };
        stamp(S, 2, x - 1, y, C_MOUTH, C_MOUTH);
        break;
    }
    case MOUTH_TALK: {
        int h = 1 + iround(clampf(open, 0, 1) * 3.0f);
        int w = h > 2 ? 4 : 3;
        for (int j = 0; j < h; j++) {
            int inset = (j == 0 || j == h - 1) && h > 2 ? 1 : 0;
            for (int i = inset; i < w - inset; i++) {
                bool tongue = h >= 3 && j == h - 2 && i > inset && i < w - inset - 1;
                px(x - w / 2 + i, y + j, tongue ? C_TONGUE : C_MOUTH);
            }
        }
        break;
    }
    case MOUTH_GRIN: {
        static const char *const S[] = { "#####", "#####", ".###." };
        stamp(S, 3, x - 2, y, C_MOUTH, C_MOUTH);
        break;
    }
    case MOUTH_FLAT: {
        static const char *const S[] = { "##" };
        stamp(S, 1, x - 1, y + 1, C_MOUTH, C_MOUTH);
        break;
    }
    }
}

static void draw_sparkle(int x, int y, float twinkle, bool front)
{
    uint8_t arm = front ? C_ACC : C_AURA2;
    uint8_t core = front ? C_WHITE : C_SPK;
    if (twinkle > 0.8f) {
        px(x, y, core);
        for (int k = 1; k <= 2; k++) {
            uint8_t c = k == 1 ? (front ? C_SPK : arm) : arm;
            px(x + k, y, c);
            px(x - k, y, c);
            px(x, y + k, c);
            px(x, y - k, c);
        }
    } else if (twinkle > 0.45f) {
        px(x, y, front ? C_SPK : arm);
        px(x + 1, y, arm);
        px(x - 1, y, arm);
        px(x, y + 1, arm);
        px(x, y - 1, arm);
    } else if (twinkle > 0.15f) {
        px(x, y, arm);
    }
}

static void draw_sparkles(const muse_pose_t *p, float cx, float cy, bool front, float speed, int count)
{
    for (int i = 0; i < count; i++) {
        float a = p->t * speed + i * TAU / count;
        float s = sinf(a);
        if ((s > 0) != front) {
            continue;
        }
        float rr = 25.0f + 2.0f * sinf(i * 1.9f + p->t * 0.7f);
        int x = iround(cx + cosf(a) * rr);
        int y = iround(cy - 3 + s * rr * 0.42f);
        float tw = 0.5f + 0.5f * sinf(p->t * 5.0f + i * 1.7f);
        draw_sparkle(x, y, tw, front);
    }
}

/* Sound waves either side of the head. */
static void draw_waves(float cx, float cy, float body_rx, float level, float t)
{
    int n = 1 + (int)(clampf(level, 0, 1) * 3.2f);
    if (n > 3) {
        n = 3;
    }
    for (int k = 0; k < n; k++) {
        float r = body_rx + 5.0f + k * 3.0f;
        int span = 2 + k;
        float flick = 0.5f + 0.5f * sinf(t * 12.0f - k * 1.4f);
        for (int side = -1; side <= 1; side += 2) {
            for (int j = -span; j <= span; j++) {
                float xo = r - (float)(j * j) / (2.0f * r) * 3.0f;
                int x = iround(cx + side * xo);
                int y = iround(cy - 2 + j);
                if (k == 0 || bayer(x, y) < 0.35f + flick * 0.65f) {
                    px(x, y, k == 0 ? C_ACC : (k == 1 ? C_G1 : C_G2));
                }
            }
        }
    }
}

static void draw_thought_dots(float x, float y, float t)
{
    int active = (int)(fracf(t * 1.6f) * 3.0f);
    for (int i = 0; i < 3; i++) {
        int bx = iround(x + i * 4);
        int by = iround(y - i * 3) - (i == active ? 1 : 0);
        uint8_t c = i == active ? C_G0 : C_ACC;
        px(bx, by, c);
        px(bx + 1, by, c);
        px(bx, by + 1, c);
        px(bx + 1, by + 1, i == active ? C_G1 : C_G2);
    }
}

static void draw_hearts(float cx, float top, float t, float amount)
{
    static const char *const HEART[] = { ".#.#.", "#o###", "#####", ".###.", "..#.." };
    for (int i = 0; i < 2; i++) {
        float ph = fracf(t * 0.9f + i * 0.5f);
        if (ph > amount) {
            continue;
        }
        int hx = iround(cx + (i ? 13 : -18) + sinf(ph * TAU + i) * 2);
        int hy = iround(top - ph * 10);
        stamp(HEART, 5, hx, hy, C_HEART, C_WHITE);
    }
}

static void draw_alert(int x, int y)
{
    static const char *const BANG[] = { ".##.", ".##.", ".##.", ".##.", "....", ".##." };
    stamp(BANG, 6, x - 2, y, C_ACC, C_ACC);
}

/* ---------------------------------------------------------------------------
 * Frame
 * ------------------------------------------------------------------------- */

/*
 * Screen pixel -> grid cell, with 0x80 set on a cell's last screen pixel. When
 * cells are 3+ pixels, that edge is drawn dimmer so the pixel grid shows.
 */
#define MAP_MAX 512
static uint8_t s_map[MAP_MAX];
static int s_size;

void cycle_pixel_set_size(int px)
{
    s_size = px < MAP_MAX ? px : MAP_MAX;
    bool grid = s_size >= 3 * W;
    for (int i = 0; i < s_size; i++) {
        int cell = i * W / s_size;
        bool edge = grid && (i + 1) * W / s_size != cell;
        s_map[i] = (uint8_t)(cell | (edge ? 0x80 : 0));
    }
}

void cycle_pixel_scale(uint16_t *dst, int stride_px, int x0, int x1, int y0, int y1)
{
    int n = x1 - x0 + 1;
    const uint8_t *xmap = &s_map[x0];
    const uint16_t *prev = NULL;
    uint8_t prev_m = 0;
    for (int y = y0; y <= y1; y++, dst += stride_px) {
        uint8_t m = s_map[y];
        if (prev && m == prev_m) {
            memcpy(dst, prev, n * sizeof(uint16_t));
            continue;
        }
        const uint8_t *row = &s_fb[(m & 0x7f) * W];
        if (m & 0x80) {
            for (int i = 0; i < n; i++) {
                dst[i] = s_pal_dim[row[xmap[i] & 0x7f]];
            }
        } else {
            for (int i = 0; i < n; i++) {
                uint8_t xm = xmap[i];
                uint8_t c = row[xm & 0x7f];
                dst[i] = xm & 0x80 ? s_pal_dim[c] : s_pal[c];
            }
        }
        prev = dst;
        prev_m = m;
    }
}


/* ---- Slogans (the owner): a 3x5 micro font and arcade text effects -------- */
static const char *const SLOGANS[] = { "MARKETPLACE", "DRIVE IMPACT", "CONNECT USERS", "MOVE FAST" };

/* Marketplace storefront badge (Mapupu's belly). Hoisted to file scope
 * so both figure paths can stamp it: the SDF path at j.cy + 7, the
 * Rig2 path at the transformed pelvis pivot. */
static const char *const SHOP_BADGE[] = {
    ".#########.",
    "###########",
    "##.##.##.##",
    "#.........#",
    "#.........#",
    "#....#....#",
    "#....#....#",
    "###########",
};
typedef struct { char ch; uint8_t r[5]; } glyph_t;
static const glyph_t FONT3X5[] = {
    { 'A', { 2, 5, 7, 5, 5 } }, { 'B', { 6, 5, 6, 5, 6 } }, { 'C', { 3, 4, 4, 4, 3 } },
    { 'D', { 6, 5, 5, 5, 6 } }, { 'E', { 7, 4, 6, 4, 7 } }, { 'F', { 7, 4, 6, 4, 4 } },
    { 'G', { 3, 4, 5, 5, 3 } }, { 'H', { 5, 5, 7, 5, 5 } }, { 'I', { 7, 2, 2, 2, 7 } },
    { 'J', { 1, 1, 1, 5, 2 } }, { 'K', { 5, 5, 6, 5, 5 } }, { 'L', { 4, 4, 4, 4, 7 } },
    { 'M', { 5, 7, 5, 5, 5 } }, { 'N', { 5, 7, 7, 7, 5 } }, { 'O', { 2, 5, 5, 5, 2 } },
    { 'P', { 6, 5, 6, 4, 4 } }, { 'Q', { 2, 5, 5, 6, 3 } }, { 'R', { 6, 5, 6, 5, 5 } },
    { 'S', { 3, 4, 2, 1, 6 } }, { 'T', { 7, 2, 2, 2, 2 } }, { 'U', { 5, 5, 5, 5, 7 } },
    { 'V', { 5, 5, 5, 5, 2 } }, { 'W', { 5, 5, 5, 7, 5 } }, { 'X', { 5, 5, 2, 5, 5 } },
    { 'Y', { 5, 5, 2, 2, 2 } }, { 'Z', { 7, 1, 2, 4, 7 } }, { '!', { 2, 2, 2, 0, 2 } },
    { '\'', { 2, 2, 0, 0, 0 } },
};
static const glyph_t *glyph_of(char ch)
{
    for (unsigned i = 0; i < sizeof(FONT3X5) / sizeof(FONT3X5[0]); i++) {
        if (FONT3X5[i].ch == ch) return &FONT3X5[i];
    }
    return NULL;
}
static int text3_w(const char *str, int scale)
{
    int n = 0;
    while (str[n]) n++;
    return n ? (n * 4 - 1) * scale : 0;
}

/* One line of slogan, arcade style: letters stamp in with a drop from
 * t0, then the whole line pixel-dissolves during st in [5.0, 5.8]. */
static void draw_line_anim(int cx, int y, const char *str, float st, float t0, uint8_t col)
{
    int w = 0;
    for (const char *p = str; *p; p++) w += 7;
    int x = cx - (w - 1) / 2;
    float dissolve = st < 5.0f ? 0.0f : st < 5.8f ? (st - 5.0f) / 0.8f : 1.0f;
    if (dissolve >= 1.0f) return;
    int li = 0;
    for (const char *cp = str; *cp; cp++, li++, x += 7) {
        float lt = t0 + li * 0.08f;
        if (st < lt || *cp == ' ') continue;
        float u = (st - lt) / 0.16f;
        if (u > 1) u = 1;
        int dy = iround(-5.0f * (1.0f - u) * (1.0f - u));
        const glyph_t *g = glyph_of(*cp);
        if (!g) continue;
        for (int r = 0; r < 5; r++) {
            for (int c = 0; c < 3; c++) {
                if (!(g->r[r] & (4 >> c))) continue;
                for (int yy = 0; yy < 2; yy++) {
                    for (int xx = 0; xx < 2; xx++) {
                        int X = x + c * 2 + xx, Y = y + dy + r * 2 + yy;
                        if (dissolve > 0 && BAYER4[Y & 3][X & 3] / 16.0f < dissolve) continue;
                        px(X, Y, col);
                    }
                }
            }
        }
    }
}

/* "MOVE FAST" with an explosion (the owner): a starburst flash, the letter
 * pixels fly out from the burst point and assemble, speed lines streak
 * past during the hold, then the letters blow apart and dissolve.
 * st runs 0..6. */
static void draw_move_fast(int cx, int cy, float st)
{
    static const char *const WORD = "MOVE FAST";
    if (st < 1.0f) {   /* burst sparks */
        for (int k = 0; k < 18; k++) {
            float ang = (hash16(k, 77) & 1023) / 1024.0f * 6.2832f;
            float spd = 14.0f + (hash16(k, 131) & 1023) / 1024.0f * 30.0f;
            float r = st * spd;
            px(cx + iround(cosf(ang) * r), cy + iround(sinf(ang) * r * 0.62f + st * st * 9.0f),
               (k & 1) ? C_WHITE : C_SPK);
        }
        if (st < 0.3f) {   /* the star itself */
            int r = 2 + iround(st / 0.3f * 7.0f);
            for (int a = 0; a < 8; a++) {
                float ang = a * 0.7854f;
                px(cx + iround(cosf(ang) * r), cy + iround(sinf(ang) * r * 0.62f), C_WHITE);
                px(cx + iround(cosf(ang) * r * 0.6f), cy + iround(sinf(ang) * r * 0.37f), C_SPK);
            }
        }
    }
    float explode = st < 4.6f ? 0.0f : (st - 4.6f) / 1.2f;
    if (explode > 0 && explode < 0.8f) {   /* blow-out sparks */
        for (int k = 0; k < 18; k++) {
            float ang = (hash16(k, 77) & 1023) / 1024.0f * 6.2832f;
            float spd = 20.0f + (hash16(k, 131) & 1023) / 1024.0f * 34.0f;
            float r = explode * spd;
            px(cx + iround(cosf(ang) * r), cy + iround(sinf(ang) * r * 0.62f + explode * explode * 12.0f),
               (k & 1) ? C_SPK : C_WHITE);
        }
    }
    if (st > 1.2f && st < 4.6f) {   /* speed lines during the hold */
        for (int k = 0; k < 3; k++) {
            int yy = cy - 6 + k * 6;
            int x1 = cx - 40 - (int)fmodf(st * 30.0f + k * 13.0f, 18.0f);
            for (int xx = x1; xx < x1 + 8; xx++) px(xx, yy, C_SPK);
        }
    }
    int li = 0, x0 = cx - 31;
    for (const char *cp = WORD; *cp; cp++, li++) {
        int lx = x0 + li * 7;
        const glyph_t *g = *cp == ' ' ? NULL : glyph_of(*cp);
        if (!g) continue;
        float ua = (st - 0.12f - li * 0.03f) / 0.7f;
        ua = ua < 0 ? 0 : ua > 1 ? 1 : ua;
        float ea = 1.0f - (1.0f - ua) * (1.0f - ua) * (1.0f - ua);
        for (int r = 0; r < 5; r++) {
            for (int c = 0; c < 3; c++) {
                if (!(g->r[r] & (4 >> c))) continue;
                for (int yy = 0; yy < 2; yy++) {
                    for (int xx = 0; xx < 2; xx++) {
                        int tx = lx + c * 2 + xx, ty = cy - 5 + r * 2 + yy;
                        int X, Y;
                        if (st < 4.6f) {
                            if (ua <= 0) continue;
                            X = cx + iround((tx - cx) * ea);
                            Y = cy + iround((ty - cy) * ea);
                        } else {
                            float dx = tx - cx, dy = ty - cy;
                            float d = sqrtf(dx * dx + dy * dy) + 1.0f;
                            float fly = explode * explode * 30.0f;
                            X = tx + iround(dx / d * fly);
                            Y = ty + iround(dy / d * fly + explode * explode * 10.0f);
                            if (explode > 0.3f && BAYER4[Y & 3][X & 3] / 16.0f < (explode - 0.3f) / 0.7f) continue;
                        }
                        px(X, Y, C_WHITE);
                    }
                }
            }
        }
    }
}

/* One lyric line, karaoke style: letters stamp in fast, hold, then
 * dissolve at the end of the line's 2.2 s slot. */
static void draw_lyric(int cx, int y, const char *str, float lt)
{
    int w = 0;
    for (const char *p = str; *p; p++) w += 7;
    int x = cx - (w - 1) / 2;
    float dissolve = lt < 1.8f ? 0.0f : (lt - 1.8f) / 0.4f;
    if (dissolve >= 1.0f) return;
    int li = 0;
    for (const char *cp = str; *cp; cp++, li++, x += 7) {
        float t0 = li * 0.045f;
        if (lt < t0 || *cp == ' ') continue;
        float u = (lt - t0) / 0.14f;
        if (u > 1) u = 1;
        int dy = iround(-4.0f * (1.0f - u) * (1.0f - u));
        const glyph_t *g = glyph_of(*cp);
        if (!g) continue;
        for (int r = 0; r < 5; r++) {
            for (int c = 0; c < 3; c++) {
                if (!(g->r[r] & (4 >> c))) continue;
                for (int yy = 0; yy < 2; yy++) {
                    for (int xx = 0; xx < 2; xx++) {
                        int X = x + c * 2 + xx, Y = y + dy + r * 2 + yy;
                        if (dissolve > 0 && BAYER4[Y & 3][X & 3] / 16.0f < dissolve) continue;
                        px(X, Y, C_WHITE);
                    }
                }
            }
        }
    }
}

/* A little quaver: head, stem and flag. */
static void draw_note(int x, int y, uint8_t col)
{
    px(x, y + 5, col); px(x + 1, y + 5, col); px(x, y + 6, col); px(x + 1, y + 6, col);
    px(x + 2, y, col); px(x + 2, y + 1, col); px(x + 2, y + 2, col);
    px(x + 2, y + 3, col); px(x + 2, y + 4, col); px(x + 2, y + 5, col);
    px(x + 3, y, col); px(x + 3, y + 1, col);
}

/* One smoothstepped leg of a dance path: adds `dx` between t0 and t1. */
static float seg_glide(float pt, float t0, float t1, float dx)
{
    if (pt <= t0) return 0;
    if (pt >= t1) return dx;
    float u = (pt - t0) / (t1 - t0);
    return dx * u * u * (3.0f - 2.0f * u);
}

/* ================= METAL SLUG DEMO (the owner concept preview) ==========
 * Same transition grammar as the Mario scene, Metal Slug flavour.
 * She finds a gun on the floor, picks it up and shrinks into mini
 * form; the battlefield slides in from the right while she walks in
 * place; she runs-and-guns right (two soldiers shot down, a grenade
 * onto a bunker, a POW freed), mortar shells arc in, and a tank boss
 * rolls up. She grows back to full size in front of it, leaps in and
 * SMASHES it, the MISSION COMPLETE banner stamps in, and she walks
 * out as the world scrolls away. */
static int s_clip_l, s_clip_r;
static int s_fig_mode;
static float s_fig_u;
static float s_tip_ang;   /* rigid tip-over for the gun pickup (0 = upright) */
static float s_spr_erase;
static int s_shx, s_shy;

static void spx(int x, int y, uint8_t c)
{
    x += s_shx;
    y += s_shy;
    if (x < s_clip_l || x >= s_clip_r) {
        return;
    }
    if (s_fig_mode == 2 && (unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H) {
        int i = y * W + x;
        if ((s_mask[i] != M_NONE || s_fb[i] == C_LEAF) && bayer(x, y) < s_fig_u) {
            return;   /* the real figure shows through the scene here */
        }
    }
    px(x, y, c);
}

static void srect(int x, int y, int w, int h, uint8_t c)
{
    for (int yy = y; yy < y + h; yy++) {
        for (int xx = x; xx < x + w; xx++) {
            spx(xx, yy, c);
        }
    }
}

static void srect_d(int x, int y, int w, int h, uint8_t c1, uint8_t c2)
{
    for (int yy = y; yy < y + h; yy++) {
        for (int xx = x; xx < x + w; xx++) {
            spx(xx, yy, ((xx + yy) & 1) ? c1 : c2);
        }
    }
}

static float msmooth(float u)
{
    u = clampf(u, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

static float marc(float r, float a, float b, float h)
{
    if (r <= a || r >= b) {
        return 0.0f;
    }
    return h * sinf(3.14159f * (r - a) / (b - a));
}

static float marc_t(float t, float a, float b, float h)
{
    if (t <= a || t >= b) {
        return 0.0f;
    }
    return h * sinf(3.14159f * (t - a) / (b - a));
}

static float mplateau(float r, float a, float b, float h, float ramp)
{
    if (r <= a || r >= b) {
        return 0.0f;
    }
    float up = (r - a) / ramp, dn = (b - r) / ramp;
    float u = up < dn ? up : dn;
    return h * clampf(u, 0.0f, 1.0f);
}

static void erase_figure(float u)
{
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            int i = y * W + x;
            if ((s_mask[i] != M_NONE || s_fb[i] == C_LEAF) && bayer(x, y) < u) {
                s_fb[i] = (uint8_t)C_BG;
            }
        }
    }
}

static uint8_t spr_ch(char ch)
{
    switch (ch) {
    case 'B': return (uint8_t)C_BM;
    case 'D': return (uint8_t)C_OUT;
    case 'K': return (uint8_t)C_SKIN;
    case 'E': return (uint8_t)C_IRIS;
    case 'N': return (uint8_t)C_NOSE;
    case 'G': return (uint8_t)C_LEAF;
    case 'W': return (uint8_t)C_WHITE;
    case 'F': return (uint8_t)C_OUT;
    case 'O': return (uint8_t)C_HEART;
    case 'T': return (uint8_t)C_SKIND;
    case 'Y': return (uint8_t)C_TONGUE;
    case 'H': return (uint8_t)C_BH;
    default: return (uint8_t)C_BG;
    }
}

static void draw_sprite(const char *const *rows, int w, int h, float cx, float feet, float cs)
{
    int cell = cs < 1.0f ? 1 : iround(cs);
    int x0 = iround(cx - w * cs * 0.5f);
    int y0 = iround(feet - h * cs);
    int sl = s_clip_l, sr = s_clip_r;   /* sprites are foreground: no scene clip */
    s_clip_l = 0;
    s_clip_r = W;
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            char ch = rows[j][i];
            if (ch == '.') {
                continue;
            }
            int dx = x0 + iround(i * cs), dy = y0 + iround(j * cs);
            if (s_spr_erase > 0.0f && bayer(dx, dy) < s_spr_erase) {
                continue;
            }
            srect(dx, dy, cell, cell, spr_ch(ch));
        }
    }
    s_clip_l = sl;
    s_clip_r = sr;
}

/* MINI_A now lives in the character file (cycle_char.h). */
/* MINI_B now lives in the character file (cycle_char.h). */
/* GUN_ITEM now lives in the character file (cycle_char.h). */
static const char *const ENEMY_A[] = {
    "..HHHH..",
    ".HHGGHH.",
    "..KKKK..",
    "...KK...",
    ".GGGGGG.",
    "GGGGGGGG",
    "..GGGG..",
    "..GDDG..",
    "..G..G..",
    "..G..G..",
    ".GG..GG.",
    ".DD..DD.",
};
static const char *const ENEMY_B[] = {
    "..HHHH..",
    ".HHGGHH.",
    "..KKKK..",
    "...KK...",
    ".GGGGGG.",
    "GGGGGGGG",
    "..GGGG..",
    "..GDDG..",
    "..G..G..",
    "...GG...",
    "..G..G..",
    ".DD..DD.",
};
static const char *const ENEMY_FALL[] = {
    "............",
    "..GGGGGGGG..",
    ".GGKKGGDDGG.",
    "GGGGGGGGGGGG",
    ".DD..DD..DD.",
};
static const char *const POW_A[] = {
    "..NNNN..",
    ".KKKKKK.",
    "..KKKK..",
    "...KK...",
    ".TTTTTT.",
    "TTTTTTTT",
    "..TTTT..",
    "..DDDD..",
    "..T..T..",
    "..T..T..",
    ".TT..TT.",
    ".DD..DD.",
};
static const char *const POW_FREE[] = {
    "..NNNN..",
    ".KKKKKK.",
    "..KKKK..",
    "T..KK..T",
    "TT.TT.TT",
    ".TTTTTT.",
    "..TTTT..",
    "..TTTT..",
    "..T..T..",
    "..T..T..",
    ".TT..TT.",
    ".DD..DD.",
};

static void draw_star(int x, int y, uint8_t c)
{
    spx(x, y, c); spx(x - 1, y, c); spx(x + 1, y, c); spx(x, y - 1, c); spx(x, y + 1, c);
}

static void draw_cloud(int x, int y)
{
    srect(x + 2, y, 10, 3, (uint8_t)C_WHITE);
    srect(x, y + 2, 14, 3, (uint8_t)C_WHITE);
    srect(x + 4, y - 2, 6, 2, (uint8_t)C_WHITE);
}

static void fill_blob(int cx, int cy, int r, uint8_t c)
{
    for (int dy = -r; dy <= r; dy++) {
        int hw = (int)sqrtf((float)(r * r - dy * dy));
        srect(cx - hw, cy + dy, hw * 2 + 1, 1, c);
    }
}

static void draw_explosion(int cx, int cy, float r, float ph)
{
    int R = (int)r;
    for (int k = 0; k < 7; k++) {   /* outer flame tongues */
        float a = k * 0.9f + ph;
        int bx = cx + (int)(cosf(a) * r * 0.55f);
        int by = cy + (int)(sinf(a) * r * 0.38f) - R / 4;
        fill_blob(bx, by, R * 2 / 5 + 1, (uint8_t)C_HEART);
    }
    for (int k = 0; k < 5; k++) {   /* mid flames */
        float a = k * 1.26f + ph * 1.7f;
        int bx = cx + (int)(cosf(a) * r * 0.3f);
        int by = cy + (int)(sinf(a) * r * 0.22f) - R / 5;
        fill_blob(bx, by, R / 3 + 1, (uint8_t)C_TONGUE);
    }
    fill_blob(cx, cy - R / 6, R / 3 + 1, (uint8_t)C_WHITE);   /* white-hot core */
    fill_blob(cx, cy + R / 3, R / 4 + 1, (uint8_t)C_TONGUE);
    for (int k = 0; k < 5; k++) {   /* debris */
        float a = k * 1.256f + ph;
        int dx = cx + (int)(cosf(a) * r * 1.3f);
        int dy = cy + (int)(sinf(a) * r * 0.55f) + (int)(r * 0.3f);
        spx(dx, dy, (uint8_t)C_OUT);
        spx(dx, dy - 1, (uint8_t)C_OUT);
    }
    if (r > 5.0f) {   /* smoke puffs boiling up */
        draw_star(cx - R / 3, cy - R - 2, (uint8_t)C_BD);
        draw_star(cx + R / 4, cy - R - 5, (uint8_t)C_WHITE);
        draw_star(cx + R / 2, cy - R - 1, (uint8_t)C_BD);
    }
}

/* MISSION COMPLETE banner: the renderer's 3x5 glyphs, stamped via spx. */
typedef struct { char ch; uint8_t r[5]; } sglyph_t;
static const sglyph_t SFONT[] = {
    { 'M', { 5, 7, 5, 5, 5 } }, { 'I', { 7, 2, 2, 2, 7 } }, { 'S', { 3, 4, 2, 1, 6 } },
    { 'O', { 2, 5, 5, 5, 2 } }, { 'N', { 5, 7, 7, 7, 5 } }, { 'C', { 3, 4, 4, 4, 3 } },
    { 'P', { 6, 5, 6, 4, 4 } }, { 'L', { 4, 4, 4, 4, 7 } }, { 'E', { 7, 4, 6, 4, 7 } },
    { 'T', { 7, 2, 2, 2, 2 } }, { '!', { 2, 2, 2, 0, 2 } },
};
static void draw_text2(int x, int y, const char *str, int maxch, uint8_t c)
{
    for (int n = 0; str[n] && n < maxch; n++) {
        const sglyph_t *g = NULL;
        for (unsigned i = 0; i < sizeof(SFONT) / sizeof(SFONT[0]); i++) {
            if (SFONT[i].ch == str[n]) {
                g = &SFONT[i];
                break;
            }
        }
        if (!g) {
            continue;
        }
        for (int j = 0; j < 5; j++) {
            for (int i = 0; i < 3; i++) {
                if ((g->r[j] >> (2 - i)) & 1) {
                    srect(x + n * 8 + i * 2, y + j * 2, 2, 2, c);
                }
            }
        }
    }
}

static void sandbags(int sx, int gt, int w, int rows)
{
    for (int r = 0; r < rows; r++) {
        int y = gt - 3 - r * 3;
        for (int bx = 0; bx < w; bx += 7) {
            if ((bx / 7 + r) % 2 == 0) {
                srect(sx + bx + (r % 2) * 3, y, 6, 3, (uint8_t)C_SKIND);
            } else {
                srect_d(sx + bx + (r % 2) * 3, y, 6, 3, (uint8_t)C_SKIND, (uint8_t)C_OUT);
            }
            spx(sx + bx + (r % 2) * 3, y, (uint8_t)C_SKIN);
        }
    }
}

static void draw_tank(int sx, int gt, int state, float mt)
{
    /* segmented treads with road wheels */
    srect(sx, gt - 7, 44, 7, (uint8_t)C_OUT);
    for (int k = 0; k < 11; k++) {
        spx(sx + 2 + k * 4, gt - 1, (uint8_t)C_BD);
    }
    for (int k = 0; k < 5; k++) {
        srect(sx + 4 + k * 8, gt - 5, 3, 3, (uint8_t)C_BD);
        spx(sx + 5 + k * 8, gt - 4, (uint8_t)C_BH);
    }
    if (state < 2) {
        srect(sx + 2, gt - 15, 40, 8, (uint8_t)C_BD);              /* hull */
        srect(sx + 2, gt - 15, 40, 1, (uint8_t)C_BH);              /* top highlight */
        srect_d(sx + 6, gt - 13, 11, 4, (uint8_t)C_LEAF, (uint8_t)C_BD);   /* camo */
        srect_d(sx + 25, gt - 14, 10, 4, (uint8_t)C_LEAF, (uint8_t)C_BD);  /* camo */
        srect(sx + 2, gt - 12, 3, 5, (uint8_t)C_BH);               /* angled glacis */
        fill_blob(sx + 35, gt - 11, 3, (uint8_t)C_NOSE);           /* Rebel roundel */
        fill_blob(sx + 35, gt - 11, 2, (uint8_t)C_WHITE);
        spx(sx + 35, gt - 11, (uint8_t)C_OUT);
        spx(sx + 34, gt - 11, (uint8_t)C_OUT);
        spx(sx + 36, gt - 11, (uint8_t)C_OUT);
        draw_star(sx + 43, gt - 21 - (int)(mt * 3.0f) % 4, (uint8_t)C_WHITE);   /* stack smoke */
        draw_star(sx + 44, gt - 25 - (int)(mt * 2.0f) % 4, (uint8_t)C_BD);
        srect(sx + 16, gt - 22, 16, 7, (uint8_t)C_BD);             /* turret */
        srect_d(sx + 19, gt - 21, 8, 3, (uint8_t)C_LEAF, (uint8_t)C_BD);
        srect(sx + 22, gt - 24, 6, 2, (uint8_t)C_BD);              /* hatch */
        srect(sx - 2, gt - 19, 18, 3, (uint8_t)C_OUT);             /* barrel */
        srect(sx - 4, gt - 20, 3, 5, (uint8_t)C_OUT);              /* muzzle brake */
        srect(sx + 41, gt - 18, 2, 6, (uint8_t)C_OUT);             /* exhaust */
        spx(sx + 29, gt - 18, (uint8_t)C_NOSE);                    /* red light */
    } else {
        srect(sx + 2, gt - 11, 40, 4, (uint8_t)C_OUT);             /* crumpled hull */
        srect_d(sx + 8, gt - 13, 15, 4, (uint8_t)C_OUT, (uint8_t)C_HEART); /* scorch */
        srect(sx + 16, gt - 15, 16, 4, (uint8_t)C_OUT);            /* turret askew */
        srect(sx + 3, gt - 13, 13, 2, (uint8_t)C_OUT);             /* barrel drooped */
        srect(sx - 2, gt - 11, 5, 2, (uint8_t)C_OUT);
        draw_star(sx + 20, gt - 19 - (int)(mt * 2.5f) % 5, (uint8_t)C_BD);   /* smoke */
        draw_star(sx + 26, gt - 22 - (int)(mt * 2.0f) % 4, (uint8_t)C_OUT);
    }
}

/* Run progress helpers so scripted events can use past/future positions. */
static float run_r(float t)
{
    float rr = clampf((t - 5.7f) / 8.3f, 0.0f, 1.0f);
    return rr < 0.85f ? rr : 0.85f + 0.12f * (1.0f - expf(-(rr - 0.85f) * 6.0f));
}
static float world_of(float t) { return run_r(t) * 150.0f; }
static float herx_of(float t) { return 30.0f + run_r(t) * 30.0f; }

static void fire_fx(float herx, float feet, float mt, int firing)
{
    int mz = (int)herx + 12, my = (int)feet - 8;
    if (CH->floor_item_is_marker) {
        /* the marker pen itself: royal cap, white barrel, royal nib
         * pointing right — held where the gun sits, firing ink
         * sparkles (royal/white tracers below, not the yellow ones) */
        int hx = (int)herx + 5, hy = (int)feet - 10;
        srect(hx, hy, 2, 3, (uint8_t)C_OUT);          /* cap */
        srect(hx + 2, hy, 1, 3, (uint8_t)C_BH);       /* cap seam */
        srect(hx + 3, hy, 4, 3, (uint8_t)C_WHITE);    /* barrel */
        srect(hx + 7, hy, 1, 2, (uint8_t)C_OUT);      /* nib cone */
        spx(hx + 8, hy + 1, (uint8_t)C_IRIS);         /* dark tip */
    } else if (CH->floor_item_is_honey) {
        /* the honey pot itself: wooden lid, amber pot (C_TONGUE is
         * yellow while a scene plays), honey drip — held where the gun
         * sits, firing the same sparkles */
        int hx = (int)herx + 6, hy = (int)feet - 10;
        srect(hx, hy - 1, 5, 1, (uint8_t)C_OUT);
        srect(hx, hy, 5, 3, (uint8_t)C_TONGUE);
        spx(hx + 4, hy + 3, (uint8_t)C_TONGUE);
    } else if (CH->floor_item_is_flower) {
        /* the flower itself: red petals, yellow centre, green stem —
         * held where the gun sits, firing the same sparkles */
        int hx = (int)herx + 6, hy = (int)feet - 10;
        srect(hx, hy, 5, 2, (uint8_t)C_NOSE);
        srect(hx + 1, hy - 1, 3, 1, (uint8_t)C_NOSE);
        spx(hx + 2, hy, (uint8_t)C_TONGUE);
        srect(hx + 2, hy + 2, 1, 3, (uint8_t)C_LEAF);
    } else {
        /* the gun itself */
        srect((int)herx + 6, (int)feet - 9, 6, 2, (uint8_t)C_OUT);
        srect((int)herx + 6, (int)feet - 7, 2, 2, (uint8_t)C_OUT);
    }
    if (!firing) {
        return;
    }
    /* Ink sparkles for the marker (royal star, royal/white tracers);
     * every other character keeps the yellow sparkles exactly. */
    uint8_t spk = CH->floor_item_is_marker ? (uint8_t)C_OUT : (uint8_t)C_TONGUE;
    if ((int)(mt * 20.0f) % 2 == 0) {
        draw_star(mz + 1, my, spk);
    }
    for (int k = 0; k < 3; k++) {
        int tx = mz + 3 + ((int)(mt * 80.0f) + k * 7) % 22;
        if (tx < W - 1) {
            spx(tx, my, (uint8_t)C_WHITE);
            spx(tx + 1, my, spk);
        }
    }
}

static void draw_bandana(float cx, float feet, float mt)
{
    int x = (int)cx, y = (int)feet;
    srect(x - 4, y - 13, 9, 1, (uint8_t)C_NOSE);   /* Marco-style red bandana */
    spx(x - 5, y - 13, (uint8_t)C_NOSE);
    spx(x - 5, y - 12 + (int)(mt * 6.0f) % 2, (uint8_t)C_NOSE);   /* knot tail flapping */
}

static const char *const GOOMBA[] = {
    "...OOOO...",
    "..OOOOOO..",
    ".OOOOOOOO.",
    ".OWWOOWWO.",
    "..OTTTTO..",
    "...TDDT...",
    "...TTTT...",
    "..DD..DD..",
    ".DDD..DDD.",
};

static const char *const GOOMBA_FLAT[] = {
    ".OOOOOOOO.",
    ".OWWDDWWO.",
    ".DDDDDDDD.",
};

static const char *const SHROOM[] = {
    "..NNNN..",
    ".NWWNNWN",
    "NNNNNNNN",
    "..KKKK..",
    "..KDDK..",
    "..KKKK..",
};

static void draw_qblock(int x, int y, bool used, int jig)
{
    y += jig;
    srect(x, y, 8, 8, used ? (uint8_t)C_SKIND : (uint8_t)C_TONGUE);
    srect(x, y, 8, 1, (uint8_t)C_OUT);
    srect(x, y + 7, 8, 1, (uint8_t)C_OUT);
    srect(x, y, 1, 8, (uint8_t)C_OUT);
    srect(x + 7, y, 1, 8, (uint8_t)C_OUT);
    if (!used) {
        spx(x + 3, y + 1, (uint8_t)C_OUT); spx(x + 4, y + 1, (uint8_t)C_OUT);
        spx(x + 2, y + 2, (uint8_t)C_OUT); spx(x + 5, y + 2, (uint8_t)C_OUT);
        spx(x + 5, y + 3, (uint8_t)C_OUT);
        spx(x + 4, y + 4, (uint8_t)C_OUT);
        spx(x + 4, y + 6, (uint8_t)C_OUT);
    }
}

static void draw_brickblock(int x, int y)
{
    srect(x, y, 8, 8, (uint8_t)C_HEART);
    srect(x, y + 3, 8, 1, (uint8_t)C_OUT);
    srect(x, y + 7, 8, 1, (uint8_t)C_OUT);
    spx(x + 4, y + 1, (uint8_t)C_OUT); spx(x + 4, y + 2, (uint8_t)C_OUT);
    spx(x + 2, y + 5, (uint8_t)C_OUT); spx(x + 6, y + 5, (uint8_t)C_OUT);
    spx(x + 2, y + 6, (uint8_t)C_OUT); spx(x + 6, y + 6, (uint8_t)C_OUT);
}

static void draw_pipe(int x, int gt)
{
    int y = gt - 14;
    srect(x, y, 14, 4, (uint8_t)C_LEAF);
    srect(x, y, 14, 1, (uint8_t)C_OUT);
    srect(x, y + 3, 14, 1, (uint8_t)C_OUT);
    srect(x, y, 1, 4, (uint8_t)C_OUT);
    srect(x + 13, y, 1, 4, (uint8_t)C_OUT);
    srect(x + 2, y + 4, 10, 10, (uint8_t)C_LEAF);
    srect(x + 2, y + 4, 1, 10, (uint8_t)C_OUT);
    srect(x + 11, y + 4, 1, 10, (uint8_t)C_OUT);
}

static void draw_coin(int cx, int cy, float spin)
{
    int w = 1 + (int)(4.0f * fabsf(cosf(spin)));
    srect(cx - w / 2, cy - 3, w, 7, (uint8_t)C_TONGUE);
    if (w >= 3) {
        srect(cx, cy - 2, 1, 5, (uint8_t)C_WHITE);
    }
}

static void mario_scene(float mt)
{
    const int GT = H - 6;                 /* ground top row */
    s_fig_mode = 0;
    s_spr_erase = 0.0f;
    s_clip_l = 0;
    s_clip_r = W;

    /* ---- opening, on the normal stage (mt < 4.05) ---- */
    if (mt < 4.35f) {
        if (mt < 1.6f) {
            draw_sprite(SHROOM, 8, 6, 30.0f, (float)GT, 1.6f);   /* the mushroom she finds */
        } else if (mt < 3.2f) {   /* she eats it: rises to her mouth, a bite gone per munch */
            float ru = msmooth((mt - 1.6f) / 1.55f);
            int bites = (mt >= 1.95f) + (mt >= 2.45f) + (mt >= 2.95f);
            draw_sprite(SHROOM, 8, 6, 30.0f, (float)GT - 24.0f * ru, 1.6f - 0.43f * bites);
            if (mt > 1.85f && mt < 2.05f) draw_star(24, GT - 27, (uint8_t)C_WHITE);
            if (mt > 2.35f && mt < 2.55f) draw_star(36, GT - 28, (uint8_t)C_SPK);
            if (mt > 2.85f && mt < 3.05f) draw_star(26, GT - 29, (uint8_t)C_WHITE);
            for (int bi = 0; bi < 3; bi++) {   /* crumbs tumbling after each bite */
                float bt = 1.95f + 0.5f * bi;
                if (mt > bt && mt < bt + 0.35f) {
                    int fall = (int)((mt - bt) * 22.0f);
                    spx(27 + bi * 2, GT - 22 + fall, (uint8_t)C_NOSE);
                    spx(32 - bi, GT - 24 + fall, (uint8_t)C_SKIN);
                }
            }
        }
        if (mt >= 3.2f && mt < 3.6f) {   /* swallowed: sparkle ring */
            draw_star(22, GT - 14, (uint8_t)C_WHITE);
            draw_star(38, GT - 10, (uint8_t)C_SPK);
            draw_star(30, GT - 19, (uint8_t)C_WHITE);
        }
        if (mt >= 3.45f) {
            erase_figure(clampf((mt - 3.45f) / 0.9f, 0.0f, 1.0f));   /* she dissolves... */
            if (mt >= 3.8f) {   /* ...and mini-Mapupu materialises, shrinking to size */
                float u = clampf((mt - 3.8f) / 0.55f, 0.0f, 1.0f);
                s_spr_erase = 1.0f - u;
                draw_sprite(CH->mini_a, 12, 14, 30.0f, (float)GT, 2.0f - 1.0f * u);
                s_spr_erase = 0.0f;
            }
        }
        return;
    }
    if (mt >= 19.7f) {
        return;   /* walk home is the plain stage again */
    }

    /* ---- horizontal scroll transitions ---- */
    int slide = 0, out = 0;
    if (mt < 6.55f) {         /* the world slides in from the right */
        slide = (int)((W + 20) * (1.0f - msmooth((mt - 4.35f) / 2.2f)));
    } else if (mt >= 17.5f) { /* ...and scrolls away to the left as she walks out */
        float u = (mt - 17.5f) / 2.2f;
        out = (int)(175.0f * u * u);
    }
    s_clip_l = slide;
    s_clip_r = W - out;

    if (mt >= 15.85f) {   /* grown back: the real figure shows through the paint */
        s_fig_mode = 2;
        s_fig_u = mt < 16.85f ? (mt - 15.85f) / 1.0f : 1.0f;
    } else {
        erase_figure(1.0f);   /* the real figure stays hidden inside the level */
    }

    /* Run progress, ease-out arrival tail, frozen at the mushroom. */
    float rr = clampf((mt - 6.55f) / 9.7f, 0.0f, 1.0f);
    float r = rr < 0.85f ? rr : 0.85f + 0.12f * (1.0f - expf(-(rr - 0.85f) * 6.0f));
    if (mt > 15.85f) {
        r = 0.907f;
    }
    float world = r * 150.0f;
    float herx = 30.0f + r * 66.0f;
    float hx = herx + world;              /* her world x */
    int shx = slide - out;                /* scene x shift */

    /* Vertical script. */
    float jy = 0.0f;
    jy += marc(r, 0.04f, 0.14f, 10.0f);
    if (hx > 42.0f && hx < 56.0f && jy > 6.0f) {
        jy = 6.0f;
    }
    jy += mplateau(r, 0.231f, 0.333f, 14.0f, 0.03f);
    jy += marc(r, 0.42f, 0.56f, 12.0f);
    jy += marc(r, 0.61f, 0.77f, 16.0f);
    float bumpB = marc(r, 0.77f, 0.87f, 10.0f);
    if (hx > 206.0f && hx < 218.0f && bumpB > 6.0f) {
        bumpB = 6.0f;
    }
    jy += bumpB;

    /* Sky and parallax backdrop. */
    srect(0, 0, W, GT, (uint8_t)C_BL);
    for (int i = 0; i < 3; i++) {
        int cx = (int)(30 + i * 120 - world * 0.35f) + shx;
        if (cx > -16 && cx < W) {
            draw_cloud(cx, 6 + (i % 2) * 5);
        }
    }
    for (int i = 0; i < 2; i++) {
        int bx = (int)(6 + i * 165 - world * 0.55f) + shx;
        for (int k = 0; k < 9; k++) {
            srect(bx + k, GT - 1 - k, 20 - 2 * k, 1, (uint8_t)C_LEAF);
        }
    }

    /* Ground, with the pit cut out. */
    int wi = iround(world);
    for (int sx = 0; sx < W; sx++) {
        int wx = sx + wi - shx;
        if (wx >= 168 && wx < 184) {
            srect(sx, GT, 1, H - GT, (uint8_t)C_SHADOW);
            continue;
        }
        spx(sx, GT, (uint8_t)C_SKIND);
        for (int y = GT + 1; y < H; y++) {
            uint8_t c = ((y - GT) % 2 == 0 && wx % 8 == ((y - GT) / 2 % 2) * 4)
                      ? (uint8_t)C_OUT : (uint8_t)C_HEART;
            spx(sx, y, c);
        }
    }

    /* Blocks and pipe (world-anchored). */
    int btop = GT - 28;
    bool usedA = mt > 7.65f;
    int jigA = (hx > 42.0f && hx < 56.0f && jy >= 5.9f && !usedA) ? -1 : 0;
    draw_qblock(46 - wi + shx, btop, usedA, jigA);
    draw_brickblock(58 - wi + shx, btop);
    draw_brickblock(66 - wi + shx, btop);
    draw_brickblock(74 - wi + shx, btop);
    bool usedB = mt > 14.75f;
    int jigB = (hx > 206.0f && hx < 218.0f && jy >= 5.9f && !usedB) ? -1 : 0;
    draw_qblock(210 - wi + shx, btop, usedB, jigB);
    draw_pipe(84 - wi + shx, GT);

    /* The mushroom monster walks left until it is stomped flat. */
    float gxw = 150.0f - 3.0f * (mt > 6.55f ? mt - 6.55f : 0.0f);
    if (r >= 0.51f) {
        gxw = 135.7f;
    }
    int gsx = iround(gxw - world) + shx;
    if (mt < 12.75f) {
        if (r >= 0.51f) {
            draw_sprite(GOOMBA_FLAT, 10, 3, (float)gsx, (float)GT, 1.0f);
            if (mt < 12.05f) {
                draw_star(gsx - 8, GT - 12, (uint8_t)C_WHITE);
                draw_star(gsx + 8, GT - 12, (uint8_t)C_WHITE);
            }
        } else {
            draw_sprite(GOOMBA, 10, 9, (float)gsx, (float)GT - (float)((int)(mt * 6.0f) % 2), 1.0f);
        }
    }

    /* Coin popping out of block A. */
    if (mt > 7.52f && mt < 8.32f) {
        float ct = mt - 7.52f;
        int cy = btop - 6 - (int)(11.0f * msmooth(ct / 0.45f));
        draw_coin(50 - wi + shx, cy, ct * 18.0f);
    }

    /* The mushroom item: emerges, slides off the block, drops, waits. */
    if (mt >= 14.75f && mt < 15.85f) {
        float ix, ib;
        if (mt < 15.35f) {
            float u = (mt - 14.75f) / 0.6f;
            ix = 214.0f;
            ib = (GT - 28) + (1.0f - u) * 6.0f;
        } else if (mt < 15.85f) {
            float u = (mt - 15.35f) / 0.5f;
            ix = 214.0f + 12.0f * u;
            ib = (GT - 28) + 28.0f * u * u;
        } else {
            ix = 226.0f;
            ib = (float)GT;
        }
        draw_sprite(SHROOM, 8, 6, ix - world + shx, ib, 1.0f);
    }

    /* Mini Mapupu: walking in place as the world arrives, running the
     * level, then dissolving as the real Mapupu grows back through. */
    if (mt < 6.55f) {
        const char *const *spr = (int)(mt * 11.0f) % 2 == 0 ? CH->mini_b : CH->mini_a;
        float ramp = mt < 4.65f ? msmooth((mt - 4.35f) / 0.3f) : 1.0f;
        float snm = sinf(mt * 11.0f);
        draw_sprite(spr, 12, 14, 30.0f, (float)GT - 0.35f * snm * snm * ramp, 1.0f);
    } else if (mt < 15.85f) {
        const char *const *spr = (jy > 1.5f || (int)(mt * 11.0f) % 2 == 0) ? CH->mini_b : CH->mini_a;
        draw_sprite(spr, 12, 14, herx, (float)GT - jy, 1.0f);
    } else if (mt < 16.85f) {
        float u = (mt - 15.85f) / 1.0f;
        s_spr_erase = u;
        draw_sprite(CH->mini_a, 12, 14, herx, (float)GT, 1.0f + 1.0f * u);
        s_spr_erase = 0.0f;
    }
}

static void slug_scene(float mt)
{
    const int GT = H - 6;
    s_fig_mode = 0;
    s_spr_erase = 0.0f;
    s_clip_l = 0;
    s_clip_r = W;
    s_shx = 0;
    s_shy = 0;
    if (mt >= 19.55f && mt < 19.85f) {   /* smash impact: the ground shakes */
        float d = 1.0f - (mt - 19.55f) / 0.3f;
        s_shx = (int)(sinf(mt * 80.0f) * 1.3f * d);
        s_shy = (int)(cosf(mt * 97.0f) * 0.8f * d);
    }

    /* ---- opening: she tips over onto the gun and grabs it (mt < 3.7) ---- */
    if (mt < 3.7f) {
        if (mt < 1.6f) {
            s_tip_ang = 0.0f;
        } else if (mt < 2.3f) {   /* the rigid tip, face first */
            s_tip_ang = -0.62f * msmooth((mt - 1.6f) / 0.7f);
        } else if (mt < 2.6f) {   /* down: a damped wobble as she settles */
            s_tip_ang = -0.62f + 0.03f * sinf((mt - 2.3f) * 22.0f) * (1.0f - (mt - 2.3f) / 0.3f);
        } else if (mt < 3.1f) {   /* tips back up, gun in paw */
            s_tip_ang = -0.62f * (1.0f - msmooth((mt - 2.6f) / 0.5f));
        } else {
            s_tip_ang = 0.0f;
        }
        if (mt < 2.75f) {   /* the gun waits on the floor ahead of her */
            draw_sprite(CH->floor_item, 9, 4, 32.0f, (float)GT, 1.5f);
            if ((int)(mt * 2.0f) % 2 == 0) {
                draw_star(26, GT - 7, (uint8_t)C_SPK);
            }
        }
        if (mt >= 2.25f && mt < 2.65f) {   /* her face lands on it: grabbed */
            draw_star(32, GT - 5, (uint8_t)C_TONGUE);
            draw_star(27, GT - 9, (uint8_t)C_WHITE);
            draw_star(37, GT - 8, (uint8_t)C_SPK);
        }
        if (mt >= 2.95f) {   /* upright again, gun in her right paw */
            draw_sprite(CH->floor_item, 9, 4, 34.0f, 62.0f, 1.5f);
        }
        if (mt >= 2.9f) {
            erase_figure(clampf((mt - 2.9f) / 0.8f, 0.0f, 1.0f));
            if (mt >= 3.2f) {   /* mini-Mapupu materialises where she stood */
                float u = clampf((mt - 3.2f) / 0.5f, 0.0f, 1.0f);
                s_spr_erase = 1.0f - u;
                draw_sprite(CH->mini_a, 12, 14, 52.0f, (float)GT, 2.0f - 1.0f * u);
                s_spr_erase = 0.0f;
                fire_fx(52.0f, (float)GT, mt, 0);
                draw_bandana(52.0f, (float)GT, mt);
            }
        }
        return;
    }
    s_tip_ang = 0.0f;
    if (mt >= 22.8f) {
        return;   /* walk home on the plain stage */
    }

    /* ---- horizontal scroll transitions ---- */
    int slide = 0, out = 0;
    if (mt < 5.7f) {
        slide = (int)((W + 20) * (1.0f - msmooth((mt - 3.7f) / 2.0f)));
    } else if (mt >= 20.6f) {
        float u = (mt - 20.6f) / 2.2f;
        out = (int)(175.0f * u * u);
    }
    s_clip_l = slide;
    s_clip_r = W - out;

    if (mt >= 17.8f) {   /* grown back / growing: the figure shows through */
        s_fig_mode = 2;
        s_fig_u = mt < 18.8f ? (mt - 17.8f) / 1.0f : 1.0f;
    } else {
        erase_figure(1.0f);
    }

    float r = run_r(mt);
    float world = world_of(mt);
    float herx = herx_of(mt);
    int wi = iround(world);
    int shx = slide - out;

    /* Vertical script: truck plateau + dodging the boss shells. */
    float jy = mplateau(r, 0.489f, 0.633f, 9.0f, 0.04f);
    jy += marc_t(mt, 15.5f, 15.85f, 5.0f);
    jy += marc_t(mt, 17.05f, 17.4f, 5.0f);

    /* Sunset sky: dusty bands running down to an orange horizon. */
    for (int y = 0; y < GT; y++) {
        uint8_t c = y < 24 ? (uint8_t)C_BH : y < 40 ? (uint8_t)C_SKIN : y < 56 ? (uint8_t)C_TONGUE
                  : (uint8_t)C_HEART;
        srect(0, y, W, 1, c);
    }
    {   /* the low sun, slow parallax */
        int sunx = (int)(100.0f - world * 0.2f) + shx, suny = 36;
        for (int dy = -7; dy <= 7; dy++) {
            int hw = dy < -4 || dy > 4 ? 4 : 7;
            srect(sunx - hw, suny + dy, hw * 2 + 1, 1, dy > 3 ? (uint8_t)C_HEART : (uint8_t)C_TONGUE);
        }
    }
    for (int i = 0; i < 3; i++) {   /* ruined skyline + smoke columns, mid parallax */
        int bx = (int)(6 + i * 95 - world * 0.45f) + shx;
        srect_d(bx, GT - 13, 20, 13, (uint8_t)C_SKIND, (uint8_t)C_BH);
        srect(bx + 3, GT - 18, 8, 5, (uint8_t)C_SKIND);
        srect(bx + 5, GT - 10, 3, 4, (uint8_t)C_OUT);   /* window hole */
        draw_star(bx + 15, GT - 22 - (int)(mt * 2.0f + i) % 5, (uint8_t)C_BD);
        draw_star(bx + 17, GT - 27 - (int)(mt * 1.6f + i) % 4, (uint8_t)C_OUT);
    }
    for (int sx = 0; sx < W; sx++) {   /* jagged jungle/ruin silhouette on the horizon */
        int wx2 = sx + (int)(world * 0.6f) - shx;
        int hh = 2 + ((wx2 * 31) % 7 + 7) % 7 / 2;
        if ((wx2 % 29) < 22) {
            srect(sx, GT - hh, 1, hh, (uint8_t)C_BD);
        }
    }

    /* Dirt: dark crust line, dense grit, shell-casing glints, deep shadow band. */
    for (int sx = 0; sx < W; sx++) {
        int wx = sx + wi - shx;
        spx(sx, GT, (wx % 3 == 0) ? (uint8_t)C_OUT : (uint8_t)C_SKIND);
        for (int y = GT + 1; y < H; y++) {
            uint8_t c = (uint8_t)C_SKIND;
            if ((wx * 7 + y * 13) % 7 == 0) {
                c = (uint8_t)C_OUT;
            } else if ((wx * 5 + y * 3) % 17 == 0) {
                c = (uint8_t)C_TONGUE;
            }
            if ((wx > 88 && wx < 102 && y < GT + 3) || (wx > 196 && wx < 208 && y < GT + 3)) {
                c = (uint8_t)C_OUT;   /* craters */
            }
            if (y >= H - 2 && ((sx + y) & 1)) {
                c = (uint8_t)C_OUT;
            }
            spx(sx, y, c);
        }
    }
    for (int gx = 12; gx < 270; gx += 23) {   /* grass tufts on the crust */
        int sx = gx - wi + shx;
        if (sx > -2 && sx < W) {
            spx(sx, GT - 1, (uint8_t)C_LEAF);
            spx(sx + 1, GT - 2, (uint8_t)C_LEAF);
            spx(sx - 1, GT - 2, (uint8_t)C_LEAF);
        }
    }

    /* Set dressing: sandbags, a shot-up wall, a watchtower, a palm. */
    sandbags(40 - wi + shx, GT, 14, 2);
    {
        static const int wallh[5] = { 6, 10, 5, 9, 7 };
        for (int k = 0; k < 5; k++) {
            srect(56 + k * 3 - wi + shx, GT - wallh[k], 3, wallh[k], (uint8_t)C_SKIND);
            spx(56 + k * 3 - wi + shx + 2, GT - wallh[k] + 2, (uint8_t)C_BD);
            spx(56 + k * 3 - wi + shx, GT - wallh[k], (uint8_t)C_SKIN);
        }
        spx(60 - wi + shx, GT - 7, (uint8_t)C_OUT);
        spx(65 - wi + shx, GT - 4, (uint8_t)C_OUT);
    }
    srect(95 - wi + shx, GT - 20, 2, 20, (uint8_t)C_OUT);
    srect(101 - wi + shx, GT - 20, 2, 20, (uint8_t)C_OUT);
    srect(92 - wi + shx, GT - 27, 14, 7, (uint8_t)C_BD);
    srect(91 - wi + shx, GT - 29, 16, 2, (uint8_t)C_OUT);
    for (int k = 0; k < 5; k++) {   /* palm fronds */
        spx(133 - wi + shx + k, GT - 24 - (k < 3 ? k : 4 - k), (uint8_t)C_LEAF);
        spx(131 - wi + shx - k, GT - 24 - (k < 3 ? k : 4 - k), (uint8_t)C_LEAF);
    }
    srect(132 - wi + shx, GT - 23, 2, 23, (uint8_t)C_OUT);

    /* The wrecked truck she runs over. */
    srect(118 - wi + shx, GT - 9, 26, 5, (uint8_t)C_BD);
    srect(138 - wi + shx, GT - 13, 8, 9, (uint8_t)C_BD);
    srect(140 - wi + shx, GT - 12, 4, 3, (uint8_t)C_BL);
    srect(122 - wi + shx, GT - 4, 5, 4, (uint8_t)C_OUT);
    srect(140 - wi + shx, GT - 4, 5, 4, (uint8_t)C_OUT);
    srect_d(120 - wi + shx, GT - 8, 9, 3, (uint8_t)C_HEART, (uint8_t)C_BD);   /* rust */
    srect_d(141 - wi + shx, GT - 12, 4, 3, (uint8_t)C_HEART, (uint8_t)C_BD);

    /* Bunker (sandbags + a soldier behind) and the POW cage. */
    if (mt < 11.5f) {
        draw_sprite(ENEMY_A, 8, 12, 176.0f - world + shx, (float)GT, 1.0f);
        sandbags(166 - wi + shx, GT, 16, 3);
    } else {
        draw_sprite(ENEMY_FALL, 12, 5, 176.0f - world + shx, (float)GT, 1.0f);
        sandbags(166 - wi + shx, GT, 16, 1);
    }
    {
        float pxw = 200.0f - world + shx;
        if (mt < 12.9f) {
            draw_sprite(POW_A, 8, 12, pxw, (float)GT, 1.0f);
            for (int bx = -6; bx <= 6; bx += 4) {
                srect((int)pxw + bx, GT - 16, 1, 16, (uint8_t)C_OUT);
            }
            srect((int)pxw - 7, GT - 17, 15, 1, (uint8_t)C_OUT);
        } else {
            draw_sprite(POW_FREE, 8, 12, pxw, (float)GT, 1.0f);
            if (mt < 13.8f) {
                draw_star((int)pxw, GT - 19, (uint8_t)C_TONGUE);
                draw_star((int)pxw - 6, GT - 16, (uint8_t)C_SPK);
            }
        }
    }

    /* Wave 1: two soldiers advance, trade fire, get shot down. */
    {
        static const float ewx[2] = { 78.0f, 96.0f };
        static const float eshot[2] = { 8.1f, 9.0f };
        for (int e = 0; e < 2; e++) {
            if (mt < 6.3f) {
                continue;
            }
            float ex;
            if (mt < eshot[e]) {
                float wal = (mt - 6.3f) * 7.0f;
                ex = ewx[e] - world - wal;
                if (ex < herx + 20.0f) {
                    ex = herx + 20.0f;
                }
            } else {   /* dead: fixed to the ground where it fell */
                float we = (eshot[e] - 6.3f) * 7.0f;
                float raw = ewx[e] - world_of(eshot[e]) - we;
                float fl = raw < herx_of(eshot[e]) + 20.0f ? herx_of(eshot[e]) + 20.0f : raw;
                ex = fl + world_of(eshot[e]) - world;
            }
            if (mt < eshot[e]) {
                const char *const *spr = (int)(mt * 7.0f + e) % 2 == 0 ? ENEMY_A : ENEMY_B;
                draw_sprite(spr, 8, 12, ex + shx, (float)GT, 1.0f);
                if (ex <= herx + 21.0f && (int)(mt * 1.4f + e) % 2 == 0) {   /* return fire */
                    int tx = (int)ex - 5 - (int)(mt * 30.0f) % 9;
                    spx(tx + shx, GT - 8, (uint8_t)C_WHITE);
                }
            } else if (mt < eshot[e] + 0.1f) {
                draw_star((int)ex + shx, GT - 7, (uint8_t)C_TONGUE);   /* hit flash */
            } else {
                draw_sprite(ENEMY_FALL, 12, 5, ex + shx, (float)GT, 1.0f);
            }
        }
    }

    /* Mortar shells arc in and burst behind her. */
    for (int sh = 0; sh < 2; sh++) {
        float t0 = sh == 0 ? 8.6f : 12.4f;
        float u = (mt - t0) / 0.8f;
        float lx = herx_of(t0 + 0.8f) - 25.0f;
        if (u > 0.0f && u < 1.0f) {
            int sx = (int)(herx + 34.0f - 59.0f * u) + shx;
            int sy = GT - 36 + (int)(u * u * 33.0f);
            draw_star(sx, sy, (uint8_t)C_OUT);
        } else if (mt >= t0 + 0.8f && mt < t0 + 1.2f) {
            draw_explosion((int)lx + shx, GT - 2, 5.0f, mt * 5.0f);
        }
    }

    /* The boss tank. */
    int tankx = 219 - wi + shx;
    int tstate = mt >= 19.55f ? 2 : (mt >= 16.6f ? 1 : 0);
    if (mt > 12.0f) {
        draw_tank(tankx, GT, tstate, mt);
        if (tstate == 1) {   /* battle damage smoke */
            draw_star(tankx + 20, GT - 23 - (int)(mt * 2.5f) % 4, (uint8_t)C_BD);
        }
        for (int sh = 0; sh < 2; sh++) {   /* its shells */
            float tf = sh == 0 ? 14.8f : 16.3f;
            float u = (mt - tf) / 0.75f;
            if (u > 0.0f && u < 1.0f) {
                float sx = (tankx - 2) + (herx_of(tf + 0.75f) - 2.0f - (tankx - 2)) * u;
                float sy = (GT - 16) + (GT - 2 - (GT - 16)) * u - sinf(3.14159f * u) * 9.0f;
                draw_star((int)sx, (int)sy, (uint8_t)C_OUT);
            } else if (mt >= tf + 0.75f && mt < tf + 1.15f) {
                draw_explosion((int)herx - 2, GT - 2, 5.5f, mt * 6.0f);
            }
        }
        if (mt >= 19.55f && mt < 20.15f) {   /* the smash lands */
            draw_explosion(tankx - 2, GT - 15, 5.0f + (mt - 19.55f) * 24.0f, mt * 7.0f);
        }
    }

    /* The grenade, tossed from the truck onto the bunker. */
    if (mt >= 10.9f && mt < 11.5f) {
        float u = (mt - 10.9f) / 0.6f;
        float gx = herx_of(10.9f) + 6.0f + (172.0f - world_of(11.5f) - (herx_of(10.9f) + 6.0f)) * u;
        float gy = (GT - 12) - sinf(3.14159f * u) * 11.0f + u * 2.0f;
        draw_star((int)gx + shx, (int)gy, (uint8_t)C_LEAF);
        spx((int)gx + shx, (int)gy, (uint8_t)C_OUT);
    } else if (mt >= 11.5f && mt < 12.0f) {
        draw_explosion(172 - wi + shx, GT - 8, 9.0f, mt * 6.0f);
    }

    /* Mini Mapupu: walks in place as the world arrives, runs the
     * level, dodges, then morphs back to full size for the smash. */
    if (mt < 5.7f) {
        const char *const *spr = (int)(mt * 11.0f) % 2 == 0 ? CH->mini_b : CH->mini_a;
        float ramp = mt < 4.0f ? msmooth((mt - 3.7f) / 0.3f) : 1.0f;
        float snm = sinf(mt * 11.0f);
        float ex = 52.0f - 22.0f * msmooth((mt - 3.7f) / 2.0f);   /* glides to the run start */
        draw_sprite(spr, 12, 14, ex, (float)GT - 0.35f * snm * snm * ramp, 1.0f);
        fire_fx(ex, (float)GT, mt, 0);
        draw_bandana(ex, (float)GT, mt);
    } else if (mt < 17.8f) {
        int firing = (mt > 7.3f && mt < 8.1f) || (mt > 8.3f && mt < 9.0f) ||
                     (mt > 12.5f && mt < 12.9f) ||
                     (mt > 15.2f && mt < 17.6f && fmodf(mt - 15.2f, 0.55f) < 0.3f);
        const char *const *spr = (jy > 1.5f || (int)(mt * 11.0f) % 2 == 0) ? CH->mini_b : CH->mini_a;
        draw_sprite(spr, 12, 14, herx, (float)GT - jy, 1.0f);
        fire_fx(herx, (float)GT - jy, mt, firing);
        draw_bandana(herx, (float)GT - jy, mt);
    } else if (mt < 18.8f) {
        float u = (mt - 17.8f) / 1.0f;
        s_spr_erase = u;
        draw_sprite(CH->mini_a, 12, 14, herx, (float)GT, 1.0f + 1.0f * u);
        s_spr_erase = 0.0f;
    }

    /* MISSION COMPLETE stamps in over the wreck, scrolls out with it. */
    if (mt >= 19.95f && mt < 22.8f) {
        int letters = 1 + (int)((mt - 19.95f) / 0.05f);
        draw_text2(37 - out, 6, "MISSION", letters, (uint8_t)C_TONGUE);
        draw_text2(33 - out, 20, "COMPLETE", letters > 7 ? letters - 7 : 0, (uint8_t)C_TONGUE);
    }
}

void cycle_pixel_render(const muse_pose_t *p)
{
    static bool s_luts;
    if (!s_luts) {
        init_luts();
        s_luts = true;
    }
    float dt = s_eyes.last_t > 0 ? clampf(p->t - s_eyes.last_t, 0, 0.2f) : 0.04f;
    s_eyes.last_t = p->t;

    muse_mode_t mode = p->mode;
    /* Powering down: the avatar waves, then nods off as the glow fades. */
    float fade = mode == MUSE_MODE_OFF ? clampf(1.0f - p->mode_t / 1.3f, 0, 1) : 1.0f;
    float happy = p->happy;
    float level = p->level;
    float t = p->t;

    /* the owner: on the idle page, rotate Mapupu through the first four faces —
     * idle, listening, thinking, speaking (never happy/love or error/
     * shocked), a new face every 5 s, full cycle 20 s. */
    /* (The idle face rotation lives in the cycle block below, keyed to
     * standing time so split stand slots keep the faces in order.) */

    /* Idle variety (the owner): a 192 s cycle that fairly distributes the
     * move types — standing, dancing, portal trips, signs, park text,
     * walking, jumping, and the two songs all take turns, never two
     * of a kind in a row:
     *   stand A (faces 1-2) -> MJ -> portal walk -> SIGN "MARKETPLACE" ->
     *   dance hop -> COUNTRY SONG (guitar, left) -> stand B (faces 3-4) ->
     *   portal jump -> PARK right "CONNECT USERS" -> Gangnam ->
     *   walk round -> SIGN "DRIVE IMPACT" -> twirl -> jump ->
     *   PARK left "MOVE FAST" -> ROCK SONG (stand mic, right) -> K-pop ->
     *   back to stand A. */
    /* Master cycle 238.4 s: the 192 s wide cycle with the MARIO scene
     * (21.8 s) inserted after stand B and the SLUG scene (24.6 s) after
     * the twirl, so dances, songs, signs and scenes stay interleaved.
     * While a scene plays the wide clock parks at 2 s (a plain stand). */
    float cyc = fmodf(t, 192.0f);
    float mmtm = -1.0f;   /* MARIO scene clock */
    float mmt = -1.0f;    /* SLUG scene clock */
    if (mode == MUSE_MODE_IDLE) {
        float master = fmodf(t, 238.4f);
        if (master < 83.0f) {
            cyc = master;
        } else if (master < 104.8f) {
            mmtm = master - 83.0f;
            cyc = 2.0f;
        } else if (master < 163.8f) {
            cyc = master - 21.8f;
        } else if (master < 188.4f) {
            mmt = master - 163.8f;
            cyc = 2.0f;
        } else {
            cyc = master - 46.4f;
        }
    }
    s_scene_pal = mmtm >= 0.0f ? 1 : mmt >= 0.0f ? 2 : 0;
    bool standing = mode == MUSE_MODE_IDLE && (cyc < 10.0f || (cyc >= 73.0f && cyc < 83.0f));
    bool dmj = mode == MUSE_MODE_IDLE && cyc >= 10.0f && cyc < 20.0f;
    bool walkwrap = mode == MUSE_MODE_IDLE && cyc >= 20.0f && cyc < 32.0f;
    bool signA = mode == MUSE_MODE_IDLE && cyc >= 32.0f && cyc < 39.0f;
    bool dhop = mode == MUSE_MODE_IDLE && cyc >= 39.0f && cyc < 49.0f;
    bool singL = mode == MUSE_MODE_IDLE && cyc >= 49.0f && cyc < 73.0f;
    bool jumpwrap = mode == MUSE_MODE_IDLE && cyc >= 83.0f && cyc < 93.0f;
    bool parkR = mode == MUSE_MODE_IDLE && cyc >= 93.0f && cyc < 103.0f;
    bool dgang = mode == MUSE_MODE_IDLE && cyc >= 103.0f && cyc < 113.0f;
    bool walking = mode == MUSE_MODE_IDLE && cyc >= 113.0f && cyc < 125.0f;
    bool signB = mode == MUSE_MODE_IDLE && cyc >= 125.0f && cyc < 132.0f;
    bool dtwirl = mode == MUSE_MODE_IDLE && cyc >= 132.0f && cyc < 142.0f;
    bool jumping = mode == MUSE_MODE_IDLE && cyc >= 142.0f && cyc < 148.0f;
    bool parkL = mode == MUSE_MODE_IDLE && cyc >= 148.0f && cyc < 158.0f;
    bool singR = mode == MUSE_MODE_IDLE && cyc >= 158.0f && cyc < 182.0f;
    bool dkpop = mode == MUSE_MODE_IDLE && cyc >= 182.0f;
    bool portal = walkwrap || jumpwrap;
    bool dance = dhop || dtwirl || dmj || dgang || dkpop;
    bool shouting = signA || signB;
    bool parktext = parkR || parkL;
    float wt = walking ? cyc - 113.0f : 0.0f;   /* 0..12 */
    float jt = jumping ? cyc - 142.0f : 0.0f;   /* 0..6 */
    float pt = walkwrap ? cyc - 20.0f : jumpwrap ? cyc - 83.0f
             : dhop ? cyc - 39.0f : dtwirl ? cyc - 132.0f : dmj ? cyc - 10.0f
             : dgang ? cyc - 103.0f : dkpop ? cyc - 182.0f : 0.0f;
    float pt_period = walkwrap ? 12.0f : 10.0f;
    float sst = signA ? cyc - 32.0f : signB ? cyc - 125.0f : 0.0f;   /* sign clock, 0..7 */
    float ptt = parkR ? cyc - 93.0f : parkL ? cyc - 148.0f : 0.0f;   /* park clock, 0..10 */
    bool pmove = parktext && (ptt < 2.0f || ptt >= 8.0f);
    float mt = ptt < 2.0f ? ptt : ptt - 8.0f;                        /* park move clock */
    float pdir = parkR ? 1.0f : -1.0f;                               /* park side: +1 = right */
    float gtL = singL ? cyc - 49.0f : 0.0f;                          /* country song clock, 0..24 */
    float gtR = singR ? cyc - 158.0f : 0.0f;                         /* rock song clock, 0..24 */
    bool singing = singL || singR;
    float sgt = singL ? gtL : gtR;                                   /* active song clock */
    bool smove = singing && (sgt < 2.0f || sgt >= 22.0f);
    float smt = sgt < 2.0f ? sgt : sgt - 22.0f;                       /* song move clock */
    float sdir = singL ? -1.0f : 1.0f;                               /* song side: -1 = left */
    float gait = walking ? wt * 7.0f : walkwrap ? pt * 14.0f : pmove ? mt * 14.0f : smove ? smt * 14.0f : 0.0f;
    /* The face rotation runs on standing time, so splitting the stand
     * into two chunks keeps the four faces in order across the cycle. */
    float stand_t = cyc < 10.0f ? cyc : 10.0f + (cyc - 73.0f);
    int face_sub = standing ? (int)(stand_t / 5.0f) % 4 : 0;
    float walk_x = 0, walk_dir = 1;
    if (walking) {
        walk_x = -12.0f * sinf(wt * 0.5236f);          /* centre→left→right→centre */
        walk_dir = cosf(wt * 0.5236f) >= 0 ? -1.0f : 1.0f;
    }
    /* Portal path: centre → out the left border → in from the right →
     * centre, always travelling left at a steady pace. */
    float portal_x = 0;
    if (portal) {
        float pd = pt * (168.0f / pt_period);          /* 84 cells out, 84 back: real edges */
        portal_x = pd <= 84.0f ? -pd : 84.0f - (pd - 84.0f);
    }
    /* Dance trips: hop rides the mirror portal trip (out the right
     * border, in from the left, back to centre). The other dances move
     * back and forth on stage, as their styles do — each gets a
     * choreography path built from gliding segments. The twirl only
     * spins while well inside the stage, never near a border. */
    float dance_x = 0;
    if (dhop) {
        float pd = pt * (168.0f / pt_period);
        dance_x = pd <= 84.0f ? pd : pd - 168.0f;
    } else if (dtwirl) {
        /* Glide right, spin, glide left, spin, glide home, spin. */
        dance_x = seg_glide(pt, 0.0f, 2.0f, 26.0f) + seg_glide(pt, 3.0f, 5.5f, -52.0f)
                + seg_glide(pt, 6.5f, 9.0f, 26.0f);
    } else if (dmj) {
        /* Glide right, spin + toe-stand there, kick-step back home. */
        dance_x = seg_glide(pt, 0.0f, 3.5f, 30.0f) + seg_glide(pt, 6.0f, 10.0f, -30.0f);
    } else if (dgang) {
        /* Ride in place, gallop right, lasso, gallop past centre, home. */
        dance_x = seg_glide(pt, 2.0f, 4.0f, 26.0f) + seg_glide(pt, 6.0f, 8.5f, -46.0f)
                + seg_glide(pt, 8.5f, 10.0f, 20.0f);
    } else if (dkpop) {
        /* Side-step right, drift left under the heart hands, hops home. */
        dance_x = seg_glide(pt, 0.0f, 3.0f, 18.0f) + seg_glide(pt, 3.0f, 5.0f, -24.0f)
                + seg_glide(pt, 7.0f, 10.0f, 6.0f) + sinf(pt * 3.0f) * 1.5f;
    }
    float park_x = parktext ? seg_glide(ptt, 0.0f, 2.0f, 44.0f * pdir) + seg_glide(ptt, 8.0f, 10.0f, -44.0f * pdir) : 0.0f;
    float sing_x = singL ? seg_glide(gtL, 0.0f, 2.0f, -44.0f) + seg_glide(gtL, 22.0f, 24.0f, 44.0f)
                 : singR ? seg_glide(gtR, 0.0f, 2.0f, 44.0f) + seg_glide(gtR, 22.0f, 24.0f, -44.0f) : 0.0f;
    float pos_x = singing ? sing_x : parktext ? park_x : walking ? walk_x : jumping ? sinf(jt * 1.047f) * 8.0f : dance ? dance_x : portal_x;

    update_palette(&SCHEMES[mode], dt);
    float blink = eyes_update(p, dt);

    memset(s_fb, C_BG, sizeof(s_fb));

    /* ---- body motion ---- */
    float bob, breathe_rate = 2.0f, lean = 0, hop = 0;
    switch (mode) {
    case MUSE_MODE_LISTENING:
        bob = sinf(t * 3.0f) * 0.6f;
        break;
    case MUSE_MODE_THINKING:
        bob = sinf(t * 2.4f) * 0.8f;
        lean = sinf(t * 1.3f) * 1.2f;
        break;
    case MUSE_MODE_SPEAKING:
        bob = sinf(t * 5.0f) * 0.6f - level * 1.5f;
        break;
    case MUSE_MODE_ERROR:
        bob = 1.0f;
        lean = sinf(t * 18.0f) * (p->mode_t < 0.6f ? 1.0f : 0.0f);
        break;
    default:
        bob = (walking || walkwrap || pmove || smove) ? fabsf(sinf(gait)) * (walking ? 1.0f : 0.8f)   /* walking bounce */
            : dmj ? (pt >= 4.5f && pt < 6.0f) ? -5.0f : pt >= 6.0f ? fabsf(sinf(pt * 7.0f)) * 0.7f : 0.0f   /* MJ: glide smooth, toe-stand rise, kick steps */
            : dgang ? fabsf(sinf(pt * 8.0f)) * 1.8f                            /* horse-ride bounce */
            : dkpop ? fabsf(sinf(pt * 6.0f)) * 0.8f                            /* idol beat bounce */
            : (jumping || jumpwrap || dhop) ? 0.0f                             /* hop drives y */
            : dtwirl ? sinf(pt * 2.0f) * 0.5f
                      : sinf(t * 1.8f) * 1.0f;
        break;
    }
    if (happy > 0) {
        hop = fabsf(sinf(t * 9.0f)) * 3.0f * happy;
    }
    if (jumping || jumpwrap) {
        hop = fabsf(sinf((jumping ? jt : pt) * 9.0f)) * 4.0f;   /* jump slots: bigger hops */
    }
    if (dhop) {
        hop = fabsf(sinf(pt * 9.0f)) * 3.5f;   /* dance hops */
    }
    if (dkpop && pt >= 7.0f) {
        hop = fabsf(sinf(pt * 9.0f)) * 2.0f;   /* K-pop V-pose hops home */
    }

    if (walking) {
        lean = walk_dir * 1.5f;   /* lean into the walk */
    } else if (pmove) {
        lean = (ptt < 2.0f ? pdir : -pdir) * 1.2f;   /* to the border, then home */
    } else if (smove) {
        lean = (sgt < 2.0f ? sdir : -sdir) * 1.2f;   /* out to her stage side, then home */
    } else if (parktext) {
        lean = 0.0f;   /* parked, facing front */
    } else if (portal) {
        lean = -1.2f;   /* travelling left */
    } else if (dance) {
        lean = dhop ? 1.2f
             : dtwirl ? ((pt >= 2.0f && pt < 3.0f) || (pt >= 5.5f && pt < 6.5f) || pt >= 9.0f) ? 0.0f
                        : (pt < 2.0f || pt >= 6.5f) ? 1.2f : -1.2f   /* lean into glides, upright to spin */
             : dmj ? (pt < 3.5f ? -1.0f : pt < 6.0f ? 0.0f : 0.8f)   /* moonwalk leans back */
             : dgang ? (pt < 2.0f ? 0.0f : pt < 4.0f ? 1.2f : pt < 6.0f ? 0.0f : pt < 8.5f ? -1.2f : 0.8f)
                     : sinf(pt * 3.0f) * 0.8f;   /* dkpop sway */
    }

    /* Boot: the avatar pops up from a squash, then opens their eyes. */
    float boot = mode == MUSE_MODE_BOOT ? clampf(p->mode_t / 1.4f, 0, 1) : 1.0f;
    float pop = mode == MUSE_MODE_BOOT ? clampf(p->mode_t / 0.6f, 0, 1) : 1.0f;
    float squash = 1.0f - (1.0f - pop) * 0.35f + sinf(pop * 3.1416f) * 0.06f;

    float breathe = sinf(t * breathe_rate + 1.0f) * 0.03f;
    if (singL && gtL >= 2.0f && gtL < 22.0f) {
        bob += fabsf(sinf(gtL * 5.6f)) * 0.6f + sinf(gtL * 3.5f) * 0.3f;   /* country two-step bounce */
        lean += sinf(gtL * 1.8f) * 0.8f;   /* sway */
    }
    if (singR && gtR >= 2.0f && gtR < 22.0f) {
        bob += fabsf(sinf(gtR * 6.3f)) * 1.1f;   /* rock bounce */
        lean += sinf(gtR * 1.8f) * 0.8f;   /* sway */
    }
    /* SLUG DEMO: walk to the gun, pick it up, stay dissolved inside
     * the level, grow at the tank, leap in and smash it, walk out. */
    if (mmtm >= 0.0f) {
        if (mmtm < 1.6f) {
            float u = msmooth(mmtm / 1.6f);
            pos_x = -34.0f * u;
            lean = -1.2f * msmooth(mmtm / 0.3f);
            float sn0 = sinf(mmtm * 11.0f);
            bob = 0.3f * sn0 * sn0;   /* gentle step bob, NOT a bound */
        } else if (mmtm < 4.35f) {
            pos_x = -34.0f;
            lean = -1.0f;   /* stays bent toward the mushroom: no lean snap */
            float bp = 0.0f;
            const float bites[3] = { 1.95f, 2.45f, 2.95f };
            for (int bi = 0; bi < 3; bi++) {
                float bd = fabsf(mmtm - bites[bi]);
                if (bd < 0.26f) {
                    bp = fmaxf(bp, 0.5f + 0.5f * cosf(3.14159f * bd / 0.26f));   /* smooth nod, no plunge */
                }
            }
            float eatbob = -0.5f - 0.7f * bp;   /* gentle munching nods; the mushroom does the acting */
            if (mmtm < 1.85f) {   /* blend out of the walk bob: no vertical pop on arrival */
                float snw = sinf(mmtm * 11.0f);
                float wb = 0.3f * snw * snw;
                float bl = msmooth((mmtm - 1.6f) / 0.25f);
                bob = wb * (1.0f - bl) + eatbob * bl;
            } else {
                bob = eatbob;   /* pose held through the dissolve as well */
            }
            if (mmtm >= 3.2f && mmtm < 3.45f) {
                squash = 1.0f + 0.05f * sinf((mmtm - 3.2f) / 0.25f * 3.14159f);   /* gulp */
            }
        } else if (mmtm < 15.65f) {
            pos_x = -34.0f;
        } else if (mmtm < 17.5f) {
            pos_x = 26.0f;
        } else if (mmtm < 19.7f) {
            pos_x = 26.0f;   /* walking out as the world scrolls away */
            lean = 1.2f * msmooth((mmtm - 17.5f) / 0.4f);
            float sn2 = sinf(mmtm * 11.0f);
            float wb2 = 0.3f * sn2 * sn2;
            bob = mmtm < 17.8f ? wb2 * msmooth((mmtm - 17.5f) / 0.3f) : wb2;
        } else {
            pos_x = 26.0f * (1.0f - msmooth((mmtm - 19.7f) / 1.9f));
            lean = 1.2f * (1.0f - msmooth((mmtm - 19.7f) / 0.5f));
            if (mmtm < 20.0f) {
                float sn3 = sinf(mmtm * 11.0f);
                bob = 0.3f * sn3 * sn3 * (1.0f - msmooth((mmtm - 19.7f) / 0.3f));
            }
        }
    }
    if (mmt >= 0.0f) {
        if (mmt < 1.6f) {
            float u = msmooth(mmt / 1.6f);
            pos_x = -12.0f * u;
            lean = -1.2f * msmooth(mmt / 0.3f);
            float sn0 = sinf(mmt * 11.0f);
            bob = 0.3f * sn0 * sn0;
        } else if (mmt < 3.7f) {
            pos_x = -12.0f;
            lean = -1.2f * (1.0f - msmooth((mmt - 1.6f) / 0.2f));   /* stands square for the tip */
            if (mmt < 1.85f) {
                float snw = sinf(mmt * 11.0f);
                bob = 0.3f * snw * snw * (1.0f - msmooth((mmt - 1.6f) / 0.25f));
            }
        } else if (mmt < 17.6f) {
            pos_x = -12.0f;
        } else if (mmt < 18.8f) {
            pos_x = -1.0f;   /* grows back in front of the tank */
        } else if (mmt < 19.35f) {
            pos_x = -1.0f + 15.0f * msmooth((mmt - 18.8f) / 0.55f);   /* the leap in */
            lean = 0.8f;
            hop = marc_t(mmt, 18.9f, 19.55f, 7.0f);
            if (mmt < 19.0f) {
                squash = 0.94f;   /* anticipation crouch */
            }
        } else if (mmt < 20.6f) {
            pos_x = 14.0f;
            if (mmt < 19.85f) {
                pos_x += sinf(mmt * 95.0f) * 0.7f * (1.0f - (mmt - 19.55f) / 0.3f);   /* impact shudder */
            }
            if (mmt >= 19.9f) {
                squash = 1.0f + 0.03f * sinf((mmt - 19.9f) * 6.0f);   /* victory bounce, gentle */
            }
        } else if (mmt < 22.8f) {
            pos_x = 14.0f;   /* walking out as the world scrolls away */
            lean = 1.2f * msmooth((mmt - 20.6f) / 0.4f);
            float sn2 = sinf(mmt * 11.0f);
            float wb2 = 0.3f * sn2 * sn2;
            bob = mmt < 20.9f ? wb2 * msmooth((mmt - 20.6f) / 0.3f) : wb2;
        } else {
            pos_x = 14.0f * (1.0f - msmooth((mmt - 22.8f) / 1.8f));
            lean = 1.2f * (1.0f - msmooth((mmt - 22.8f) / 0.5f));
            if (mmt < 24.3f && mmt >= 24.0f) {
                float sn3 = sinf(mmt * 11.0f);
                bob = 0.3f * sn3 * sn3 * (1.0f - msmooth((mmt - 24.0f) / 0.3f));
            } else if (mmt < 24.0f) {
                float sn3 = sinf(mmt * 11.0f);
                bob = 0.3f * sn3 * sn3;
            }
        }
    }
    avatar_t j;
    j.a = 16.0f * (1 + breathe) * (2.0f - squash) + level * 0.8f;
    j.b = 23.0f * (1 - breathe) * squash;
    j.cx = (W * 0.5f) + lean + pos_x;   /* wide stage: centre of 128 */
    j.cy = 56.5f + (float)(H - 64) - j.b + bob * 0.5f - hop;   /* feet stay near the ground (tall stage lift) */
    j.fa = j.a * 0.66f;
    j.fb = 7.4f * squash;
    j.fx = j.cx + lean * 0.3f;
    j.fy = j.cy - j.b * 0.30f + bob * 0.3f;

    /* ---- background layers ---- */
    float aura_r = 29.0f + level * 4.0f + sinf(t * 1.5f) * 1.0f;
    float aura_s = (0.75f * boot + level * 0.4f) * fade;
    draw_aura(j.cx, j.cy - 3, aura_r, aura_s);
    if (mode == MUSE_MODE_LISTENING) {
        draw_rings(j.cx, j.fy + 2, t, level, 0.9f);
    } else if (mode == MUSE_MODE_SPEAKING) {
        draw_rings(j.cx, j.fy + 2, t, level, 0.6f);
    }
    draw_shadow(j.cx, 58.5f + (float)(H - 64), 13.0f - hop * 0.8f);

    float spk_speed = mode == MUSE_MODE_THINKING ? 2.8f : mode == MUSE_MODE_LISTENING ? 1.2f
                    : mode == MUSE_MODE_SPEAKING ? 1.5f : 0.6f;
    int spk_count = mode == MUSE_MODE_BOOT ? (int)(boot * 6) : (int)(6 * fade);
    draw_sparkles(p, j.cx, j.cy, false, spk_speed, spk_count);

    /* ---- limbs ---- */
    float base = j.cy + j.b;
    limb_t feet[2];
    float step = mode == MUSE_MODE_SPEAKING ? sinf(t * 5.0f) * 0.6f
               : walking ? sinf(wt * 7.0f) * 1.3f
               : walkwrap ? sinf(pt * 14.0f) * 1.2f
               : pmove ? sinf(gait) * 1.2f
               : smove ? sinf(gait) * 1.2f
               : dmj ? ((pt < 3.5f || pt >= 6.0f) ? sinf(pt * 7.0f) * 1.2f : 0.0f)
               : dgang ? sinf(pt * 8.0f) * 1.3f
               : dkpop ? (pt < 3.0f ? sinf(pt * 6.0f) * 1.1f : 0.0f) : 0.0f;
    float stride = walking ? sinf(wt * 7.0f) * 2.2f : walkwrap ? sinf(pt * 14.0f) * 2.2f : pmove ? sinf(gait) * 2.2f : smove ? sinf(gait) * 2.2f
               : dmj ? ((pt < 3.5f || pt >= 6.0f) ? sinf(pt * 7.0f) * 2.0f : 0.0f)
               : dgang ? sinf(pt * 8.0f) * 2.4f
               : dkpop ? (pt < 3.0f ? sinf(pt * 6.0f) * 1.6f : 0.0f) : 0.0f;
    feet[0] = (limb_t){ j.cx - 7.0f + stride, base - 0.5f + ((happy > 0 || jumping || jumpwrap || dhop || (dkpop && pt >= 7.0f)) ? hop * 0.3f : step), -0.15f };
    feet[1] = (limb_t){ j.cx + 7.0f - stride, base - 0.5f + ((happy > 0 || jumping || jumpwrap || dhop || (dkpop && pt >= 7.0f)) ? hop * 0.3f : -step), 0.15f };
    if (mmt >= 0.0f && (mmt < 1.85f || mmt >= 20.6f)) {
        float st = sinf(mmt * 11.0f) * 1.2f;   /* SLUG DEMO: walk gait, ends amplitude-blended */
        float amp = 1.0f;
        if (mmt >= 1.6f && mmt < 1.85f) amp = 1.0f - msmooth((mmt - 1.6f) / 0.25f);
        if (mmt >= 20.6f && mmt < 20.9f) amp = msmooth((mmt - 20.6f) / 0.3f);
        if (mmt >= 23.8f) amp = 1.0f - msmooth((mmt - 23.8f) / 0.8f);
        st *= amp;
        feet[0].x += st;
        feet[1].x -= st;
    }

    limb_t arms[2];
    float adx = j.a + 0.3f;
    float ay = j.cy + 4.0f;
    switch (mode) {
    case MUSE_MODE_LISTENING:
        /* Hands raised beside the face, like cupping an ear. */
        arms[0] = (limb_t){ j.cx - adx + 1.0f, j.fy + 5.0f, 0.55f };
        arms[1] = (limb_t){ j.cx + adx - 1.0f, j.fy + 5.0f, -0.55f };
        break;
    case MUSE_MODE_THINKING:
        /* One paw up to the chin. */
        arms[0] = (limb_t){ j.cx - adx, ay, -0.35f };
        arms[1] = (limb_t){ j.cx + 7.5f, j.fy + j.fb + 3.5f, -1.1f };
        break;
    case MUSE_MODE_OFF: {
        float w = sinf(t * 12.0f) * 0.35f * fade;
        arms[0] = (limb_t){ j.cx - adx, ay, -0.3f };
        arms[1] = (limb_t){ j.cx + adx + 1.0f, j.cy - 4.0f, -2.3f - w };
        break;
    }
    case MUSE_MODE_SPEAKING: {
        float w = sinf(t * 7.0f) * (0.25f + level * 0.45f);
        arms[0] = (limb_t){ j.cx - adx, ay - 1.0f, -0.4f - w };
        arms[1] = (limb_t){ j.cx + adx, ay - 1.0f, 0.4f - w };
        break;
    }
    case MUSE_MODE_IDLE:
        if (singL && gtL >= 2.0f && gtL < 22.0f) {
            /* Arms reach to the guitar: one paw on the body (strumming),
             * one up the neck (fretting) — the paws are stamped on top
             * of the guitar in the guitar block below. */
            float ggx = j.cx - 1.0f, ggy = j.cy + 11.0f;
            arms[0] = (limb_t){ ggx + sinf(gtL * 12.6f) * 1.1f, ggy - 2.0f, 0.8f + sinf(gtL * 12.6f) * 0.5f };   /* boom-chicka strum */
            arms[1] = (limb_t){ ggx + 15.6f, ggy - 11.0f, -2.0f };   /* fretting */
        } else if (singR && gtR >= 2.0f && gtR < 22.0f) {
            /* Rock star: both paws free — one rocks out toward the
             * audience, the other fist-pumps the beat. */
            arms[0] = (limb_t){ j.cx - adx - 2.0f, j.cy + 2.0f + sinf(gtR * 6.3f) * 1.2f, 1.2f };
            arms[1] = (limb_t){ j.cx + adx + 2.0f, j.cy - 8.0f + (sinf(gtR * 6.3f) > 0.6f ? -2.0f : 0.0f), -2.4f };
        } else if (shouting && sst < 5.2f) {
            /* Holding the sign up overhead. */
            arms[0] = (limb_t){ j.cx - adx - 2.0f, j.cy - 6.0f, 2.5f };
            arms[1] = (limb_t){ j.cx + adx + 2.0f, j.cy - 6.0f, -2.5f };
        } else if (dmj) {
            if (pt < 3.5f) {          /* moonwalk glide: stiff swing, point */
                float w = sinf(pt * 7.0f) * 0.2f;
                arms[0] = (limb_t){ j.cx - adx - 1.0f, j.cy + 1.0f, 0.3f + w };
                arms[1] = (limb_t){ j.cx + adx + 1.0f, j.cy + 1.0f, -1.1f - w };
            } else if (pt < 4.5f) {   /* spin: arms out */
                arms[0] = (limb_t){ j.cx - adx - 1.0f, j.cy + 1.0f, 1.2f };
                arms[1] = (limb_t){ j.cx + adx + 1.0f, j.cy + 1.0f, -1.2f };
            } else if (pt < 6.0f) {   /* toe stand: one arm up, freeze */
                arms[0] = (limb_t){ j.cx - adx - 1.0f, j.cy + 1.0f, 0.2f };
                arms[1] = (limb_t){ j.cx + adx + 1.0f, j.cy - 4.0f, -2.6f };
            } else {                  /* kick steps with pointing arms */
                float s = sinf(pt * 7.0f) > 0 ? 1.0f : -1.0f;
                arms[0] = (limb_t){ j.cx - adx - 1.0f, j.cy + 1.0f, 0.4f + s * 0.7f };
                arms[1] = (limb_t){ j.cx + adx + 1.0f, j.cy + 1.0f, -0.4f + s * 0.7f };
            }
        } else if (dgang) {
            if (pt >= 4.0f && pt < 6.0f) {   /* lasso: one arm up, circling */
                arms[0] = (limb_t){ j.cx - adx - 1.0f, j.cy + 4.0f, 0.9f };
                arms[1] = (limb_t){ j.cx + adx + 1.0f, j.cy - 5.0f, -2.4f + sinf(pt * 12.0f) * 0.5f };
            } else {                          /* riding: both hands on the reins */
                arms[0] = (limb_t){ j.cx - adx - 1.0f, j.cy + 4.0f, 0.9f };
                arms[1] = (limb_t){ j.cx + adx + 1.0f, j.cy + 4.0f, -0.9f };
            }
        } else if (dkpop) {
            if (pt < 3.0f) {          /* beat waves, alternating */
                float s = sinf(pt * 6.0f) > 0 ? 1.0f : -1.0f;
                arms[0] = (limb_t){ j.cx - adx - 1.0f, j.cy - 2.0f, 1.4f + s * 0.9f };
                arms[1] = (limb_t){ j.cx + adx + 1.0f, j.cy - 2.0f, -1.4f + s * 0.9f };
            } else if (pt < 5.0f) {   /* heart hands overhead */
                arms[0] = (limb_t){ j.cx - adx + 2.0f, j.cy - 6.0f, 2.7f };
                arms[1] = (limb_t){ j.cx + adx - 2.0f, j.cy - 6.0f, -2.7f };
            } else if (pt < 7.0f) {   /* finger heart at the cheek */
                arms[0] = (limb_t){ j.cx - adx - 1.0f, j.cy + 1.0f, 0.4f };
                arms[1] = (limb_t){ j.cx + j.fa * 0.8f, j.cy - j.b * 0.30f + 2.0f, -1.8f };
            } else {                  /* V pose hops */
                arms[0] = (limb_t){ j.cx - adx - 1.0f, j.cy - 4.0f, 2.5f };
                arms[1] = (limb_t){ j.cx + adx + 1.0f, j.cy - 4.0f, -2.5f };
            }
        } else if (dhop) {
            /* Hop dance: both arms up on each hop, down between. */
            float up = sinf(pt * 9.0f) > 0 ? 1.0f : 0.0f;
            arms[0] = (limb_t){ j.cx - adx - 1.0f, j.cy - 2.0f - up * 2.0f, 0.5f + up * 1.9f };
            arms[1] = (limb_t){ j.cx + adx + 1.0f, j.cy - 2.0f - up * 2.0f, -0.5f - up * 1.9f };
        } else if (dtwirl) {
            /* Twirl: arms out to the sides. */
            arms[0] = (limb_t){ j.cx - adx - 1.0f, j.cy + 1.0f, 1.2f };
            arms[1] = (limb_t){ j.cx + adx + 1.0f, j.cy + 1.0f, -1.2f };
        } else if (jumping || jumpwrap) {
            /* Jumping: arms up and wiggling, like the happy pose. */
            float wig = sinf((jumping ? jt : pt) * 14.0f) * 0.25f;
            arms[0] = (limb_t){ j.cx - adx - 1.0f, j.cy - 4.0f, 2.4f + wig };
            arms[1] = (limb_t){ j.cx + adx + 1.0f, j.cy - 4.0f, -2.4f - wig };
        } else if (walking || walkwrap || pmove || smove) {
            /* Walking: arms swing against the stride. */
            float w = sinf(gait) * 0.30f;
            arms[0] = (limb_t){ j.cx - adx, ay - 1.0f, -0.35f - w };
            arms[1] = (limb_t){ j.cx + adx, ay - 1.0f, 0.35f - w };
        } else if (face_sub == 1) {
            /* Listening pose: hands raised beside the face. */
            arms[0] = (limb_t){ j.cx - adx + 1.0f, j.fy + 5.0f, 0.55f };
            arms[1] = (limb_t){ j.cx + adx - 1.0f, j.fy + 5.0f, -0.55f };
        } else if (face_sub == 2) {
            /* Thinking pose: one paw up to the chin. */
            arms[0] = (limb_t){ j.cx - adx, ay, -0.35f };
            arms[1] = (limb_t){ j.cx + 7.5f, j.fy + j.fb + 3.5f, -1.1f };
        } else if (face_sub == 3) {
            /* Speaking pose: arms out, gently waving. */
            float w = sinf(t * 7.0f) * 0.35f;
            arms[0] = (limb_t){ j.cx - adx, ay - 1.0f, -0.4f - w };
            arms[1] = (limb_t){ j.cx + adx, ay - 1.0f, 0.4f - w };
        } else {
            float sway = sinf(t * 1.8f + 0.6f) * 0.08f;
            arms[0] = (limb_t){ j.cx - adx, ay, -0.3f + sway };
            arms[1] = (limb_t){ j.cx + adx, ay, 0.3f - sway };
        }
        break;
    default: {
        float sway = sinf(t * 1.8f + 0.6f) * 0.08f;
        if (happy > 0) {
            /* Arms up and wiggling. */
            float wig = sinf(t * 14.0f) * 0.25f;
            arms[0] = (limb_t){ j.cx - adx - 1.0f, j.cy - 4.0f, 2.4f + wig };
            arms[1] = (limb_t){ j.cx + adx + 1.0f, j.cy - 4.0f, -2.4f - wig };
        } else {
            arms[0] = (limb_t){ j.cx - adx, ay, -0.3f + sway };
            arms[1] = (limb_t){ j.cx + adx, ay, 0.3f - sway };
        }
        break;
    }
    }
    /* SLUG DEMO: arms up for the boss-smash leap, slamming down on impact. */
    if (mmt >= 18.8f && mmt < 19.35f) {
        arms[0] = (limb_t){ j.cx - j.a - 3.0f, j.fy - 12.0f, 0.9f };
        arms[1] = (limb_t){ j.cx + j.a + 3.0f, j.fy - 12.0f, -0.9f };
    } else if (mmt >= 19.35f && mmt < 19.95f) {
        arms[0] = (limb_t){ j.cx - j.a - 5.0f, j.cy + 12.0f, 1.3f };
        arms[1] = (limb_t){ j.cx + j.a + 5.0f, j.cy + 12.0f, -1.3f };
    }
    /* ---- figure ---- */
    float eye_y;   /* set by both figure paths below; the MJ shades need it */
    /* Rig2 path (2026-12-07, Slug/Mario grow-back fix): the SDF path
     * resets s_mask inside draw_avatar every frame, but the Rig2 path
     * never did — the mask accumulated every figure position from
     * every past frame, so when a scene set s_fig_mode=2 the
     * show-through check in spx() skipped the whole band the figure
     * had ever stood in, blacking out the scene behind the grown-back
     * figure and clipping MISSION COMPLETE. Clear it here, every
     * frame, for both paths (draw_avatar re-clears it anyway). */
    memset(s_mask, 0, sizeof(s_mask));
    if (s_fig_rig2) {
        /* Rig2 path: the cycle drivers become a rig pose, the warp
         * renders the figure into its 256x160 framebuffer, and the
         * composite drops it 2:1 into the template grid. bob/hop move
         * the whole figure at composite time (rig_y0); lean becomes a
         * small tip; the arms come from the switch above. The badge is
         * stamped at the pelvis pivot (same rows as the SDF path); the
         * sprout is baked into Mapupu's rest capture, and the face is
         * baked in too (blink/happy overlays happen inside the warp).
         * Costumes below (fedora, guitar, afro, shades, mic, sign)
         * still run, on the rig-derived anchors in j. */
        rig2_drivers_t drv;
        memset(&drv, 0, sizeof(drv));
        drv.pos_x = pos_x; drv.bob = bob; drv.hop = hop; drv.lean = lean;
        drv.gait = gait; drv.t = t;
        drv.armL = arms[0].angle; drv.armR = arms[1].angle;
        drv.happy = happy;
        drv.standing = standing; drv.dance = dance;
        drv.dmj = dmj; drv.dgang = dgang; drv.dkpop = dkpop;
        drv.dhop = dhop; drv.dtwirl = dtwirl;
        drv.walking = walking; drv.walkwrap = walkwrap;
        drv.pmove = pmove; drv.smove = smove;
        drv.singL = singL; drv.singR = singR;
        drv.gtL = gtL; drv.gtR = gtR; drv.pt = pt;
        drv.jumping = jumping; drv.jumpwrap = jumpwrap;
        pose2_t rp;
        rig2_cycle_pose(&drv, &rp);
        rig2_render_pose(&rp, t, rp.face);
        float rig_x0 = 64.0f + pos_x;
        float rig_y0 = 72.5f + bob * 0.5f - hop - 1.0f;
        rig2_composite(s_fb, s_mask, rig_x0, rig_y0, s_scene_pal != 0 && CH->scene_flat);
        rig2_anchor_t an;
        rig2_anchors(&rp, rig_x0, rig_y0, &an);
        j.cx = rig_x0; j.cy = an.chest_y; j.a = an.body_hw; j.b = j.cy - an.hat_y;
        j.fx = an.eye_x; j.fy = an.eye_y + 0.5f; j.fa = an.face_hw;
        adx = j.a + 0.3f;   /* sign sticks + any later anchor use the rig width */
        if (CH->badge) {
            stamp(SHOP_BADGE, 8, iround(j.cx) - 5, iround(an.belly_y), C_WHITE, C_WHITE);
        }
    } else {
        draw_avatar(&j, arms, feet);
    }
    eye_y = j.fy - 0.5f;

    if (!s_fig_rig2) {
    /* A white Facebook Marketplace storefront badge on the belly: awning
     * with a scalloped fringe, shop walls, a centre door post and a base.
     * Mapupu only — a shop on a dress makes no sense. */
    if (CH->badge) {
        stamp(SHOP_BADGE, 8, iround(j.cx) - 5, iround(j.cy + 7.0f), C_WHITE, C_WHITE);
    }

    /* The little green sprout on top of the hood, between the ears.
     * Mapupu only. */
    if (CH->sprout) {
        static const char *const SPROUT[] = { "#...#", "##.##", ".###.", "..#..", "..#.." };
        stamp(SPROUT, 5, iround(j.cx) - 2, iround(j.cy - j.b) - 5, C_LEAF, C_LEAF);
    }

    /* ---- face ---- */
    /* eye_y is set above the branch (both figure paths set j.fy). */
    float eye_dx = j.fa * 0.48f - 1.0f;   /* the owner: eyes 1 px closer together */
    eye_style_t style = EYES_NORMAL;
    float open = 1.0f - blink;
    mouth_t mouth = MOUTH_SMILE;
    float mouth_open = 0;

    switch (mode) {
    case MUSE_MODE_BOOT:
        open = p->mode_t < 0.9f ? 0.0f : clampf((p->mode_t - 0.9f) / 0.3f, 0, 1);
        break;
    case MUSE_MODE_IDLE:
        /* Rotate through the first four faces (see idle_sub above);
         * face_sub is 0 while walking, so the face rests. */
        if (face_sub == 1) { style = EYES_WIDE; mouth = MOUTH_O; }
        else if (face_sub == 2) { style = EYES_BLUE; open *= 0.85f; mouth = MOUTH_HMM; }
        else if (face_sub == 3) { mouth = MOUTH_TALK; mouth_open = 0.30f + 0.25f * (0.5f + 0.5f * sinf(t * 22.0f)); }
        else mouth = MOUTH_O;   /* the owner: same little "o" mouth as listening */
        break;
    case MUSE_MODE_LISTENING:
        style = EYES_WIDE;
        mouth = MOUTH_O;
        break;
    case MUSE_MODE_THINKING:
        style = EYES_BLUE;   /* the owner: thinking keeps the first draft's blue eyes */
        open *= 0.85f;
        mouth = MOUTH_HMM;
        break;
    case MUSE_MODE_SPEAKING:
        mouth = MOUTH_TALK;
        mouth_open = level * 1.3f + 0.1f * (0.5f + 0.5f * sinf(t * 22.0f));
        break;
    case MUSE_MODE_ERROR:
        style = EYES_X;
        mouth = MOUTH_FLAT;
        break;
    case MUSE_MODE_OFF:
        open = clampf((1.0f - p->mode_t / 1.0f) * 1.5f, 0, 1);
        mouth = MOUTH_SMILE;
        break;
    default:
        break;
    }
    if (singing && sgt >= 2.5f && sgt < 22.0f && mode != MUSE_MODE_ERROR) {
        mouth = MOUTH_TALK;
        mouth_open = 0.45f + 0.45f * sinf(sgt * 7.0f);   /* singing */
    }
    if (shouting && mode != MUSE_MODE_ERROR) {
        style = EYES_WIDE;
        mouth = MOUTH_TALK;
        mouth_open = sst < 4.4f ? 0.9f : sst < 5.2f ? 0.9f * (1.0f - (sst - 4.4f) / 0.8f) : 0.0f;
        if (sst >= 5.2f) mouth = MOUTH_SMILE;
    }
    if ((happy > 0.2f || jumping || jumpwrap || dance) && mode != MUSE_MODE_ERROR) {
        style = EYES_HAPPY;
        mouth = MOUTH_GRIN;
    }

    float gaze_x = walking ? walk_dir * 0.7f : portal ? -0.7f : dance ? lean * 0.58f : s_eyes.gx;   /* look where walking */
    if (pmove) gaze_x = (ptt < 2.0f ? pdir : -pdir) * 0.7f;
    else if (parktext) gaze_x = -pdir * 0.8f;   /* parked: watch the slogan */
    if (smove) gaze_x = (sgt < 2.0f ? sdir : -sdir) * 0.7f;
    else if (singing) gaze_x = -sdir * 0.8f;   /* performing: watch the lyrics */
    draw_eye(j.fx - eye_dx, eye_y, open, style, gaze_x, s_eyes.gy);
    draw_eye(j.fx + eye_dx, eye_y, open, style, gaze_x, s_eyes.gy);

    /* Tiny brows for the expressive states. */
    int bl = iround(j.fx - eye_dx), br = iround(j.fx + eye_dx), by = iround(eye_y) - 4;
    if (mode == MUSE_MODE_THINKING || (mode == MUSE_MODE_IDLE && face_sub == 2)) {
        px(bl - 1, by + 1, C_BROW); px(bl, by + 1, C_BROW);
        px(br - 1, by, C_BROW); px(br, by - 1, C_BROW);
    } else if (mode == MUSE_MODE_LISTENING || (mode == MUSE_MODE_IDLE && (face_sub == 0 || face_sub == 1))) {
        /* Raised brows; idle gets the same ones as listening (the owner). */
        px(bl - 1, by - 1, C_BROW); px(bl, by - 1, C_BROW);
        px(br - 1, by - 1, C_BROW); px(br, by - 1, C_BROW);
    }

    float blush = 0.55f + happy * 0.45f + (mode == MUSE_MODE_SPEAKING ? 0.15f : 0.0f);
    draw_blush(iround(j.fx - j.fa * 0.72f), iround(eye_y + 2), blush);
    draw_blush(iround(j.fx + j.fa * 0.72f), iround(eye_y + 2), blush);

    /* Mapupu's tiny red nose, with the mouth just below it.
     * Mapupu only. */
    if (CH->nose) {
        static const char *const NOSE[] = { ".#.", "###" };
        stamp(NOSE, 2, iround(j.fx) - 1, iround(eye_y + 3), C_NOSE, C_NOSE);
    }
    draw_mouth(iround(j.fx), iround(eye_y + 4), mouth, mouth_open);
    }   /* end SDF-only badge/sprout/face (Rig2 bakes all three in) */

    /* ---- foreground ---- */
    draw_sparkles(p, j.cx, j.cy, true, spk_speed, spk_count);

    float top = j.cy - j.b;
    if (mode == MUSE_MODE_LISTENING || mode == MUSE_MODE_SPEAKING) {
        draw_waves(j.cx, j.fy + 2, j.a, level, t);
    }
    if (mode == MUSE_MODE_THINKING) {
        draw_thought_dots(j.cx + 14, top + 2, t);
    }
    if (happy > 0) {
        draw_hearts(j.cx, top + 1, t, happy);
    }
    if (mode == MUSE_MODE_ERROR) {
        draw_alert(iround(j.cx + 18), iround(top - 1));
    }

    /* Michael Jackson: black fedora between the ears and sunglasses —
     * drawn on the head's own masked pixels, so the spin carries them. */
    if (dmj) {
        int hx = iround(j.cx), hy = iround(j.cy - j.b);
        for (int x = hx - 6; x <= hx + 5; x++) {
            for (int y = hy - 3; y <= hy; y++) px(x, y, C_OUT);       /* crown */
            px(x, hy + 1, C_WHITE);                                  /* band */
        }
        for (int x = hx - 10; x <= hx + 9; x++) px(x, hy + 2, C_OUT); /* brim */
        int ey = iround(eye_y), ex = iround(j.fx), ew = iround(j.fa * 0.62f);
        for (int x = ex - ew; x <= ex + ew; x++) {
            for (int y = ey - 1; y <= ey + 1; y++) px(x, y, C_OUT);   /* shades */
        }
    }

    /* Guitar song (the owner): she walks to the left, takes out a guitar
     * and sings the Marketplace jingle, one short line at a time, in
     * the space to her right. */
    if (singL && gtL >= 2.0f && gtL < 22.0f) {
        /* cowboy hat (country style): wide cream brim and crown with a
         * red band, drawn around the ears, not over them */
        {
            int hx = iround(j.cx), hy = iround(j.cy - j.b) + 1;
            for (int xx = -13; xx <= 13; xx++) {   /* brim, tips turned up */
                int yy = hy + 3 - (abs(xx) > 9 ? 1 : 0);
                for (int k = 0; k < 2; k++)
                    if (!CH->hat_skip_ear || s_mask[(yy + k) * W + hx + xx] != M_EAR) px(hx + xx, yy + k, k ? C_SKIND : C_SKIN);
            }
            for (int yy = hy - 3; yy <= hy + 2; yy++) {   /* crown + band */
                for (int xx = -6; xx <= 6; xx++) {
                    if (CH->hat_skip_ear && s_mask[yy * W + hx + xx] == M_EAR) continue;
                    px(hx + xx, yy, yy >= hy + 1 ? C_NOSE : C_SKIN);
                }
            }
        }
        /* guitar, bigger: red body at her front, long neck up right */
        float gx = j.cx - 1.0f, gy = j.cy + 11.0f;   /* in front of her body, low and to the left */
        for (int yy = -8; yy <= 8; yy++) {
            for (int xx = -9; xx <= 9; xx++) {
                float d = (xx * xx) / 81.0f + (yy * yy) / 56.0f;
                if (d <= 1.0f) px(iround(gx + xx), iround(gy + yy), d > 0.82f ? C_OUT : C_NOSE);
            }
        }
        for (int yy = -1; yy <= 1; yy++)   /* sound hole */
            for (int xx = -1; xx <= 1; xx++)
                px(iround(gx) + xx, iround(gy) + yy, C_OUT);
        /* neck: light wood, one continuous thick line so it reads
         * against the dark stage, frets marked along it */
        for (int k = 0; k <= 16; k++) {
            float fk = k / 16.0f;
            int nx = iround(gx + 6.0f + fk * 13.0f), ny = iround(gy - 5.0f - fk * 8.0f);
            for (int o = -1; o <= 1; o++) px(nx, ny + o, C_SKIND);
            if (k == 5 || k == 10) { px(nx, ny - 1, C_OUT); px(nx, ny, C_OUT); px(nx, ny + 1, C_OUT); }
        }
        px(iround(gx + 20.0f), iround(gy - 14.0f), C_SKIND); px(iround(gx + 21.0f), iround(gy - 15.0f), C_SKIND);
        px(iround(gx + 20.0f), iround(gy - 13.0f), C_SKIND); px(iround(gx + 21.0f), iround(gy - 14.0f), C_SKIND);
        /* hands ON the guitar: fretting paw gripping the neck, strum
         * paw over the sound hole, swinging with the strum */
        for (int yy = -2; yy <= 2; yy++) {
            for (int xx = -2; xx <= 2; xx++) {
                if (xx * xx + yy * yy * 2 <= 6)
                    px(iround(gx + 15.6f) + xx, iround(gy - 11.0f) + yy, yy == 2 ? C_OUT : C_BM);
                if (xx * xx + yy * yy * 2 <= 6) {
                    int sx2 = iround(gx + sinf(gtL * 12.6f) * 2.2f) + xx, sy2 = iround(gy - 2.0f) + yy;
                    px(sx2, sy2, yy == 2 ? C_OUT : C_BM);
                }
            }
        }
        /* lyrics, one short line at a time */
        static const char *const LYRICS[] = {
            "BUY IT LOCAL", "SELL IT FAST", "POST A PHOTO", "MAKE A DEAL",
            "MARKETPLACE", "HIDDEN GEMS", "NEW FRIENDS", "PICKUP TODAY"
        };
        float sing_t = gtL - 3.0f;
        if (sing_t >= 0) {
            int li = (int)(sing_t / 2.2f);
            if (li < 8) draw_lyric(86, 21, LYRICS[li], sing_t - li * 2.2f);
        }
        /* musical notes drifting up */
        if (gtL >= 3.0f) {
            for (int k = 0; k < 4; k++) {
                float ph = fmodf(gtL * 0.55f + k * 0.31f, 1.0f);
                int nx = iround(j.cx + 16.0f + k * 15.0f + sinf(ph * 9.0f + k) * 2.0f);
                int ny = iround(46.0f - ph * 26.0f);
                if (ph < 0.92f) draw_note(nx, ny, (k & 1) ? C_WHITE : C_SPK);
            }
        }
    }

    /* Rock song (the owner): she walks to the right, dressed as a rock
     * star — big afro, sunglasses, mic in paw — and sings the rock
     * jingle in the space to her left. */
    if (singR && gtR >= 2.0f && gtR < 22.0f) {
        /* afro: a big puffy cluster across the top of the hood,
         * wrapped around the ears, not over them. Mapupu only — the
         * girl keeps her bob, plus the sunglasses and mic below. */
        if (CH->afro) {
            static const int8_t BUMPS[][3] = {
                { -11, 2, 4 }, { -7, 0, 5 }, { -3, -1, 5 }, { 2, -1, 5 }, { 7, 0, 5 }, { 11, 2, 4 },
                { -8, 3, 4 }, { 0, 2, 5 }, { 8, 3, 4 }
            };
            int hx = iround(j.cx), hy = iround(j.cy - j.b) + 2;
            for (unsigned bi = 0; bi < sizeof(BUMPS) / sizeof(BUMPS[0]); bi++) {
                int bx = hx + BUMPS[bi][0], by = hy + BUMPS[bi][1], br = BUMPS[bi][2];
                for (int yy = -br; yy <= br; yy++) {
                    for (int xx = -br; xx <= br; xx++) {
                        if (xx * xx + yy * yy > br * br) continue;
                        int X = bx + xx, Y = by + yy;
                        if (X < 0 || X >= W || Y < 0 || Y >= H) continue;
                        if (s_mask[Y * W + X] == M_EAR) continue;
                        px(X, Y, C_OUT);
                    }
                }
            }
            for (int k = 0; k < 14; k++) {   /* puff texture */
                int X = hx - 12 + (hash16(k, 41) % 25), Y = hy - 3 + (hash16(k, 97) % 7);
                if (get_px(X, Y) == C_OUT) px(X, Y, C_OUT2);
            }
        }
        /* sunglasses: sharp triangular rock shades, points down
         * toward the nose, joined by a bridge */
        {
            int ey = iround(j.fy - 0.5f), fx = iround(j.fx), hw = iround(j.fa * 0.66f);
            for (int r = 0; r < 5; r++) {
                int yy = ey - 2 + r, trim = r * 2;
                for (int xx = fx - hw + trim; xx <= fx - 3; xx++) px(xx, yy, C_SHADOW);
                for (int xx = fx + 3; xx <= fx + hw - trim; xx++) px(xx, yy, C_SHADOW);
                if (r <= 1) for (int xx = fx - 2; xx <= fx + 2; xx++) px(xx, yy, C_SHADOW);
            }
            px(fx - hw + 2, ey - 2, C_WHITE); px(fx - hw + 3, ey - 2, C_WHITE); px(fx - hw + 3, ey - 1, C_WHITE);
            px(fx + 4, ey - 2, C_WHITE); px(fx + 5, ey - 2, C_WHITE);
        }
        /* stand mic: a pole on a tripod in front of her, its head
         * angled up to her mouth — both paws stay free */
        {
            int sx = iround(j.cx - j.a * 0.52f - 5.0f);
            int top = iround(j.fy + 2.0f), base = 58;
            for (int yy = top; yy <= base; yy++) { px(sx, yy, C_BL); px(sx + 1, yy, C_OUT); }
            px(sx - 3, base, C_OUT); px(sx - 2, base, C_OUT); px(sx - 1, base - 1, C_OUT);
            px(sx + 3, base, C_OUT); px(sx + 4, base, C_OUT); px(sx + 2, base - 1, C_OUT);
            int hx2 = sx + 4, hy2 = top - 2;
            for (int k = 1; k < 4; k++) { px(sx + 1 + k, top - (k + 1) / 2, C_BL); px(sx + 1 + k, top - (k + 1) / 2 + 1, C_OUT); }
            for (int yy = -3; yy <= 3; yy++)
                for (int xx = -3; xx <= 3; xx++)
                    if (xx * xx + yy * yy <= 9) px(hx2 + xx, hy2 + yy, (xx + yy) % 2 ? C_BH : C_BL);
            px(hx2 - 1, hy2 - 1, C_WHITE); px(hx2 + 1, hy2, C_WHITE);
        }
        /* lyrics, one short line at a time, in the space to her left */
        static const char *const LYRICS[] = {
            "SELL IT LOUD", "BUY IT NOW", "MAKE NOISE", "PRICES DROP",
            "MARKETPLACE", "ROCK IT OUT", "HOT DEALS", "ALL NIGHT"
        };
        float sing_t = gtR - 3.0f;
        if (sing_t >= 0) {
            int li = (int)(sing_t / 2.2f);
            if (li < 8) draw_lyric(42, 21, LYRICS[li], sing_t - li * 2.2f);
        }
        /* twinkling stage stars */
        for (int k = 0; k < 6; k++) {
            int X = 8 + (hash16(k, 7) % 110), Y = 4 + (hash16(k, 23) % 16);
            if (fmodf(gtR * 2.0f + k * 0.37f, 1.0f) < 0.55f) {
                px(X, Y, C_SPK); px(X - 1, Y, C_SPK); px(X + 1, Y, C_SPK); px(X, Y - 1, C_SPK); px(X, Y + 1, C_SPK);
            }
        }
        /* notes drifting up to her left */
        if (gtR >= 3.0f) {
            for (int k = 0; k < 4; k++) {
                float ph = fmodf(gtR * 0.55f + k * 0.31f, 1.0f);
                int nx = iround(j.cx - 18.0f - k * 13.0f + sinf(ph * 9.0f + k) * 2.0f);
                int ny = iround(46.0f - ph * 26.0f);
                if (ph < 0.92f) draw_note(nx, ny, (k & 1) ? C_WHITE : C_SPK);
            }
        }
    }

    /* Sign slot (the owner): she holds the slogan overhead while it plays
     * the arcade-title sequence — sign drops in with a bounce, letters
     * stamp in one by one, a shine sweeps across, letters dissolve,
     * sign slides away. Slot A shouts MARKETPLACE, slot B DRIVE IMPACT. */
    if (shouting) {
        float st = sst;
        const char *word = signA ? SLOGANS[0] : SLOGANS[1];
        int tw = text3_w(word, 2);
        int sw = tw + 12, sx = 64 - sw / 2;
        float syf;
        if (st < 0.35f) {         /* drop in with overshoot */
            float u = st / 0.35f;
            syf = -18.0f + 20.0f * (1.0f + 2.70158f * powf(u - 1.0f, 3.0f) + 1.70158f * powf(u - 1.0f, 2.0f));
        } else if (st < 5.2f) {   /* hold: gentle bob */
            syf = 2.0f + sinf((st - 0.35f) * 6.2832f) * 0.5f;
        } else {                  /* slide away */
            float u = (st - 5.2f) / 0.6f;
            syf = 2.0f - 22.0f * u * u;
        }
        int sy = iround(syf);
        if (sy > -18) {
            for (int yy = sy; yy < sy + 18; yy++)
                for (int xx = sx; xx < sx + sw; xx++)
                    px(xx, yy, (xx == sx || yy == sy || xx == sx + sw - 1 || yy == sy + 17) ? C_OUT : C_WHITE);
            if (st > 2.2f && st < 3.0f) {   /* shine sweep */
                int shx = sx + 2 + (int)((st - 2.2f) / 0.8f * (sw - 6));
                for (int yy = sy + 2; yy < sy + 16; yy++)
                    for (int xx = shx; xx < shx + 3 && xx < sx + sw - 1; xx++)
                        if (get_px(xx, yy) == C_WHITE) px(xx, yy, C_SPK);
            }
            float dissolve = st < 4.4f ? 0.0f : st < 5.2f ? (st - 4.4f) / 0.8f : 1.0f;
            int li = 0;
            for (const char *cp = word; *cp; cp++, li++) {
                float lt = 0.35f + li * 0.09f;
                if (st < lt || *cp == ' ') continue;
                float u = (st - lt) / 0.18f;
                if (u > 1) u = 1;
                int dy = iround(-5.0f * (1.0f - u) * (1.0f - u));
                int lx = 64 - tw / 2 + li * 8, ly = sy + 4 + dy;
                const glyph_t *g = glyph_of(*cp);
                if (!g) continue;
                for (int r = 0; r < 5; r++) {
                    for (int c = 0; c < 3; c++) {
                        if (!(g->r[r] & (4 >> c))) continue;
                        for (int yy = 0; yy < 2; yy++) {
                            for (int xx = 0; xx < 2; xx++) {
                                int X = lx + c * 2 + xx, Y = ly + r * 2 + yy;
                                if (dissolve > 0 && BAYER4[Y & 3][X & 3] / 16.0f < dissolve) continue;
                                px(X, Y, C_OUT);
                            }
                        }
                    }
                }
            }
            if (sy > -10) {
                int h1 = iround(j.cx - adx - 2.0f), h2 = iround(j.cx + adx + 2.0f);
                for (int yy = sy + 18; yy < sy + 23 && yy < 40; yy++) { px(h1, yy, C_OUT); px(h2, yy, C_OUT); }
            }
        }
    }

    /* Park slots (the owner): parked at a border, the slogan plays in the
     * vacated space. Right park: CONNECT USERS at the left. Left park:
     * MOVE FAST at the right, with the explosion. */
    if (parkR && ptt >= 2.0f && ptt < 8.0f) {
        float st = ptt - 2.0f;
        uint8_t col = fmodf(st, 1.0f) < 0.85f ? C_WHITE : C_SPK;   /* arcade blink */
        draw_line_anim(32, 20, "CONNECT", st, 0.2f, col);
        draw_line_anim(32, 36, "USERS", st, 0.45f, col);
    }
    if (parkL && ptt >= 2.0f && ptt < 8.0f) {
        draw_move_fast(94, 28, ptt - 2.0f);
    }

    /* Scenes paint over the stage. */
    if (mmtm >= 0.0f) {
        mario_scene(mmtm);
    }
    if (mmt >= 0.0f) {
        slug_scene(mmt);
    }

    /* Spins (twirl dance, MJ): rotate ONLY the figure's own pixels —
     * everything the draw pass masked, plus the sprout — so she turns
     * as one rigid body. The background, aura and sparkles stay put. */
    float roll_ang = 0;
    bool do_roll = false;
    if (dtwirl) {
        /* Spins only in the stationary windows, well inside the stage. */
        float st = (pt >= 2.0f && pt < 3.0f) ? pt - 2.0f
                 : (pt >= 5.5f && pt < 6.5f) ? pt - 5.5f
                 : (pt >= 9.0f) ? pt - 9.0f : -1.0f;
        if (st >= 0) {
            do_roll = true;
            roll_ang = st * 6.2832f;   /* one full spin per window */
        }
    } else if (dmj && pt >= 3.5f && pt < 4.5f) {
        do_roll = true;
        roll_ang = (pt - 3.5f) * 6.2832f;
    }
    if (s_tip_ang != 0.0f) {   /* the gun-pickup tip beats any dance spin */
        do_roll = true;
        roll_ang = s_tip_ang;
    }
    if (do_roll) {
        static uint8_t tmp[W * H] EXT_RAM_BSS_ATTR;
        static uint8_t tmp_mask[W * H] EXT_RAM_BSS_ATTR;
        memcpy(tmp, s_fb, sizeof(tmp));
        memcpy(tmp_mask, s_mask, sizeof(tmp_mask));
        float ca = cosf(roll_ang), sa = sinf(roll_ang);
        float ccx = j.cx, ccy = j.cy - 4.0f;
        if (s_tip_ang != 0.0f) {
            ccx = 50.0f;
            ccy = (float)(H - 6 - 2);
        }
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                int i = y * W + x;
                bool was_fig = tmp_mask[i] != M_NONE || tmp[i] == C_LEAF;
                float dx = x + 0.5f - ccx, dy = y + 0.5f - ccy;
                int sx = iround(ccx + dx * ca + dy * sa - 0.5f);
                int sy = iround(ccy - dx * sa + dy * ca - 0.5f);
                bool src_fig = false;
                uint8_t sc = (uint8_t)C_BG;
                if ((unsigned)sx < (unsigned)W && (unsigned)sy < (unsigned)H) {
                    int si = sy * W + sx;
                    src_fig = tmp_mask[si] != M_NONE || tmp[si] == C_LEAF;
                    sc = tmp[si];
                }
                if (src_fig) {
                    s_fb[i] = sc;
                } else if (was_fig) {
                    s_fb[i] = (uint8_t)C_BG;   /* the figure rolled away from here */
                }
            }
        }
    }

}

/* ---------- figure-solidity census (host diagnostics only) ----------
 * Same interior-hole metric as rig-generic's rig_census: a pixel counts
 * as an interior hole when the part mask is empty, it is NOT reachable
 * from the border through mask-empty cells, and the framebuffer there
 * is background black. The spin pass and dissolves can tear a figure;
 * this catches it. 0 enclosed is the bar (Rig2 v5). */
int cycle_census(int *out_enclosed, int *out_ncomp, int *out_max, char *detail, int dlen)
{
    static unsigned char vis[128 * 80], enc[128 * 80], seen[128 * 80];
    static int stack[128 * 80];
    memset(vis, 0, sizeof(vis));
    memset(enc, 0, sizeof(enc));
    memset(seen, 0, sizeof(seen));
    const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
    int sp = 0;
    for (int x = 0; x < W; x++) {
        if (s_mask[x] == M_NONE && !vis[x]) { vis[x] = 1; stack[sp++] = x; }
        int j = (H - 1) * W + x;
        if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; }
    }
    for (int y = 0; y < H; y++) {
        int j = y * W;
        if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; }
        j = y * W + W - 1;
        if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; }
    }
    while (sp > 0) {
        int cur = stack[--sp], cx = cur % W, cy = cur / W;
        for (int k = 0; k < 4; k++) {
            int nx = cx + dx[k], ny = cy + dy[k];
            if (nx < 0 || nx >= W || ny < 0 || ny >= H) continue;
            int j = ny * W + nx;
            if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; }
        }
    }
    int bx0 = W, by0 = H, bx1 = -1, by1 = -1, nfig = 0;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (s_mask[y * W + x] != M_NONE) {
        nfig++;
        if (x < bx0) bx0 = x;
        if (x > bx1) bx1 = x;
        if (y < by0) by0 = y;
        if (y > by1) by1 = y;
    }
    int enclosed = 0;
    if (nfig) {
        for (int y = by0; y <= by1; y++) for (int x = bx0; x <= bx1; x++) {
            int j = y * W + x;
            if (s_mask[j] == M_NONE && !vis[j] && s_fb[j] == C_BG) { enc[j] = 1; enclosed++; }
        }
    }
    int ncomp = 0, mx = 0, off = 0;
    if (detail && dlen > 0) detail[0] = 0;
    for (int y = by0; y <= by1 && ncomp < 64; y++) for (int x = bx0; x <= bx1; x++) {
        int j = y * W + x;
        if (!enc[j] || seen[j]) continue;
        int sz = 0, sx = 0, sy = 0, x0 = x, x1 = x, y0 = y, y1 = y;
        sp = 0; stack[sp++] = j; seen[j] = 1;
        while (sp > 0) {
            int cur = stack[--sp], cx = cur % W, cy = cur / W;
            sz++; sx += cx; sy += cy;
            if (cx < x0) x0 = cx;
            if (cx > x1) x1 = cx;
            if (cy < y0) y0 = cy;
            if (cy > y1) y1 = cy;
            for (int k = 0; k < 4; k++) {
                int nx = cx + dx[k], ny = cy + dy[k];
                if (nx < bx0 || nx > bx1 || ny < by0 || ny > by1) continue;
                int nj = ny * W + nx;
                if (enc[nj] && !seen[nj]) { seen[nj] = 1; stack[sp++] = nj; }
            }
        }
        if (sz > mx) mx = sz;
        if (detail && off < dlen - 64)
            off += snprintf(detail + off, dlen - off, "%d@%d,%d[%d..%d,%d..%d];",
                            sz, sx / sz, sy / sz, x0, x1, y0, y1);
        ncomp++;
    }
    *out_enclosed = enclosed; *out_ncomp = ncomp; *out_max = mx;
    return 0;
}

/* ---------------------------------------------------------------------------
 * Character-page preview support (the owner 2026-12-07)
 * ------------------------------------------------------------------------- */
/*
 * Pure readers for the Character page's static rest previews: the figure's
 * bounding box in the 128x80 grid (from s_mask, the same mask the scene
 * show-through and the census use), one grid cell's palette index, and
 * the RGB565 colour behind an index. They do not write anything, so they
 * cannot change the render -- the SDF regression is unaffected.
 */
void cycle_pixel_figure_bbox(int *x0, int *y0, int *x1, int *y1)
{
    int bx0 = W, by0 = H, bx1 = -1, by1 = -1;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            if (s_mask[y * W + x] != M_NONE) {
                if (x < bx0) bx0 = x;
                if (x > bx1) bx1 = x;
                if (y < by0) by0 = y;
                if (y > by1) by1 = y;
            }
        }
    }
    *x0 = bx0;
    *y0 = by0;
    *x1 = bx1;
    *y1 = by1;
}

uint8_t cycle_pixel_fb_index(int x, int y)
{
    if (x < 0 || x >= W || y < 0 || y >= H) {
        return C_BG;
    }
    return s_fb[y * W + x];
}

uint16_t cycle_pixel_pal_rgb565(uint8_t idx)
{
    return s_pal[idx % C_COUNT];
}
