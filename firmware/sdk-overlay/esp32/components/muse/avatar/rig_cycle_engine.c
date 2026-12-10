/*
 * rig_cycle_engine.c - Rig2 figure engine for the firmware-cycle template.
 *
 * GENERATED from engine/rig_engine.c (Rig2 v5 generic engine) by
 * make_rig_cycle_engine.py. Do not hand-edit: re-run the script, and
 * keep the list of transforms in its docstring in sync.
 *
 * What this copy adds over the original: a figure-only render entry
 * point rig2_render_pose() (explicit pose2_t, no floor/shadow/prop/
 * sparkles), read access to the 256x160 index framebuffer + part mask,
 * pose landmarks (rig2_marks), face geometry measured off the rest
 * capture (rig2_face_geom), and per-character rebuild of the cached
 * skin/palette/prop spot. The 14 s demo render is renamed to
 * rig2_render_demo() and is otherwise byte-identical code, so the
 * demo-equivalence gate can compare it against the original frame
 * by frame.
 */
#include "rig.h"
#include "rig_cycle.h"
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#else
#define EXT_RAM_BSS_ATTR
#endif

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>

#define W MUSE_PX_W
#define H MUSE_PX_H



static const rig_char_t *CH;
void rig_set_character(const rig_char_t *ch) { CH = ch; }
const rig_char_t *rig_character(void) { return CH; }

static uint16_t s_pal[C_COUNT], s_pal_dim[C_COUNT];
static uint8_t s_fb[W * H] EXT_RAM_BSS_ATTR;
static uint8_t s_mask[W * H] EXT_RAM_BSS_ATTR;

static uint16_t rgb565(uint32_t c)
{
    return (uint16_t)(((c >> 19) & 31) << 11 | ((c >> 10) & 63) << 5 | ((c >> 3) & 31));
}
static int iround(float v) { return (int)floorf(v + 0.5f); }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static void px(int x, int y, uint8_t c, uint8_t m)
{
    if ((unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H) {
        s_fb[y * W + x] = c;
        s_mask[y * W + x] = m;
    }
}


/* ---------- skeleton: pivots come from the character ---------- */

enum { B_ROOT, B_PELVIS, B_CHEST, B_HEAD, B_ARML, B_ARMR, B_FOOTL, B_FOOTR, B_COUNT };
static uint8_t s_boneA[256 * 160] EXT_RAM_BSS_ATTR;
static uint8_t s_boneB[256 * 160] EXT_RAM_BSS_ATTR;
static uint8_t s_wB[256 * 160] EXT_RAM_BSS_ATTR;   /* 0..255 weight of bone B */

static float smooth01(float v) { v = clampf(v, 0.0f, 1.0f); return v * v * (3.0f - 2.0f * v); }

static void build_skin(void)
{
    /* Rebuild when the character changes (the original cached once
     * per process; this binary renders both characters). */
    static const rig_char_t *done_ch;
    if (done_ch == CH) return;
    done_ch = CH;
    for (int ty = 0; ty < CH->rest_h; ty++) {
        for (int tx = 0; tx < CH->rest_w; tx++) {
            int i = ty * CH->rest_w + tx;
            uint8_t m = CH->rest_msk[i];
            if (m == M_NONE) { s_boneA[i] = B_ROOT; continue; }
            float sx = tx + CH->rest_ox, sy = ty + CH->rest_oy;
            uint8_t a = B_ROOT, b = B_ROOT;
            float w = 0.0f;
            if (m == M_EAR || m == M_FACE) {
                a = B_HEAD;
            } else if (m == M_ARM) {
                a = sx < 128.0f ? B_ARML : B_ARMR;
            } else if (m == M_FOOT) {
                /* Feet are their own bones now: a foot lifts off the
                 * floor while the other stays planted, so she steps /
                 * taps when she dances. Left shoe is left of centre. */
                a = sx < 128.0f ? B_FOOTL : B_FOOTR;
            } else {   /* M_BODY: bands down the spine (from the character) */
                if (sy <= CH->band_head_end) a = B_HEAD;
                else if (sy < CH->band_chest_head_end) { a = B_CHEST; b = B_HEAD; w = smooth01((CH->band_chest_head_end - sy) / (CH->band_chest_head_end - CH->band_head_end)); }
                else if (sy <= CH->band_chest_end) a = B_CHEST;
                else if (sy < CH->band_pelvis_blend_end) { a = B_CHEST; b = B_PELVIS; w = smooth01((sy - CH->band_chest_end) / (CH->band_pelvis_blend_end - CH->band_chest_end)); }
                else if (sy <= CH->band_pelvis_end) a = B_PELVIS;
                else if (sy < CH->band_root_blend_end) { a = B_PELVIS; b = B_ROOT; w = smooth01((sy - CH->band_pelvis_end) / (CH->band_root_blend_end - CH->band_pelvis_end)); }
                else a = B_ROOT;
            }
            s_boneA[i] = a;
            s_boneB[i] = b;
            s_wB[i] = (uint8_t)(w * 255.0f);
        }
    }
}

/* ---------- 2D affine helpers ---------- */
typedef struct { float a, b, c, d, e, f; } mat_t;   /* x'=a x + b y + e, y'=c x + d y + f */
static mat_t mat_identity(void) { return (mat_t){ 1, 0, 0, 1, 0, 0 }; }
static mat_t mat_mul(mat_t m, mat_t n)   /* m ∘ n (n applied first) */
{
    return (mat_t){
        m.a * n.a + m.b * n.c, m.a * n.b + m.b * n.d,
        m.c * n.a + m.d * n.c, m.c * n.b + m.d * n.d,
        m.a * n.e + m.b * n.f + m.e, m.c * n.e + m.d * n.f + m.f,
    };
}
static mat_t mat_rot(float px_, float py_, float ang)
{
    float co = cosf(ang), si = sinf(ang);
    return (mat_t){ co, -si, si, co, px_ - co * px_ + si * py_, py_ - si * px_ - co * py_ };
}
static void mat_apply(mat_t m, float x, float y, float *ox, float *oy)
{
    *ox = m.a * x + m.b * y + m.e;
    *oy = m.c * x + m.d * y + m.f;
}

/* ---------- demo pose ---------- */
/* pose2_t/key2_t live in rig_cycle.h now (shared with the template). */
static const key2_t KEYS2[] = {
    { 0.0f,  { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.0f, 0.0f } },
    { 2.2f,  { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.0f, 0.0f } },
    { 3.4f,  { 0, 0, -0.14f, -0.10f, 0.05f, -0.12f, 0.12f, 0, 0, 0.0f, 0.0f } },       /* bow (limited) */
    { 4.4f,  { 0, 0, 0.02f, 0.02f, 0, 0, 0, 0, 0, 0.0f, 0.0f } },
    { 5.2f,  { -0.06f, 0, -0.22f, -0.07f, 0.09f, -0.55f, 0.06f, 4.0f, 0, 0.0f, 0.0f } },   /* lean in */
    { 6.6f,  { -0.12f, 0, -0.46f, -0.14f, 0.18f, -1.00f, 0.10f, 10.0f, 0, 0.0f, 0.0f } },  /* hip hinge: paw lands */
    { 7.4f,  { -0.12f, 0, -0.46f, -0.14f, 0.18f, -1.00f, 0.10f, 10.0f, 0, 0.0f, 0.0f } },  /* grab */
    { 8.6f,  { -0.04f, 0, 0.02f, 0.02f, 0, 0.55f, 0.10f, 0, 1, 4.0f, 0.0f } },        /* up, gun in left paw */
    { 10.2f, { 0, 0, 0, 0, 0, 0.10f, -1.00f, 0, 1, 0.0f, 4.0f } },                    /* catch pose, right paw up */
    { 11.8f, { 0, 0, 0, 0, 0, 1.20f, -0.30f, 0, 1, 4.0f, 0.0f } },                    /* wave (left), gun in right */
    { 12.6f, { 0, -2.0f, 0, 0, -0.05f, 2.30f, -2.30f, 0, 1, 0.0f, 4.0f } },           /* stretch */
    { 13.4f, { 0, 0, 0.02f, 0.02f, 0, 0.05f, -0.05f, 0, 0, 0.0f, 0.0f } },
    { 14.0f, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.0f, 0.0f } },
};
#define NKEYS2 (sizeof(KEYS2) / sizeof(KEYS2[0]))

/* Head cap (the owner 2026-12-05, from the 126-pose sweep): head alone at 0.30
 * opens a 39 px slit under the chin; 0.18 alone is 13 px. Keep |head| <= 0.10
 * from neutral, except inside a full bend (sink >= 8 or waist <= -0.35),
 * where 0.18 is the top of the usable range (demo lean: sink 10, waist -0.46,
 * head 0.18, 4 px). Lower bound stays -0.10 in both cases. */
static float clamp_head(float head, float sink, float waist)
{
    float lim = (sink >= 8.0f || waist <= -0.35f) ? 0.18f : 0.10f;
    return clampf(head, -0.10f, lim);
}

static pose2_t pose2_at(float t)
{
    if (t <= KEYS2[0].t) return KEYS2[0].p;
    for (unsigned i = 1; i < NKEYS2; i++) {
        if (t <= KEYS2[i].t) {
            float u = smooth01((t - KEYS2[i - 1].t) / (KEYS2[i].t - KEYS2[i - 1].t));
            const pose2_t *A = &KEYS2[i - 1].p, *B = &KEYS2[i].p;
            pose2_t r;
            r.tip = A->tip + (B->tip - A->tip) * u;
            r.dy = A->dy + (B->dy - A->dy) * u;
            r.waist = A->waist + (B->waist - A->waist) * u;
            r.chest = A->chest + (B->chest - A->chest) * u;
            r.head = A->head + (B->head - A->head) * u;
            r.armL = A->armL + (B->armL - A->armL) * u;
            r.armR = A->armR + (B->armR - A->armR) * u;
            r.sink = A->sink + (B->sink - A->sink) * u;
            r.footL = A->footL + (B->footL - A->footL) * u;
            r.footR = A->footR + (B->footR - A->footR) * u;
            r.head = clamp_head(r.head, r.sink, r.waist);
            r.face = u < 0.5f ? A->face : B->face;
            return r;
        }
    }
    return KEYS2[NKEYS2 - 1].p;
}

static void bone_mats(const pose2_t *p, mat_t out[B_COUNT])
{
    mat_t root = mat_identity();
    root.f += p->dy;
    /* Bend model: feet and the body base (ROOT bone) stay planted - the
     * tip rotates only the pelvis chain about the ground pivot, the
     * pelvis joint sinks a little (butt back), and the rest is a hip
     * hinge. Nothing shears, nothing deflates. */
    mat_t sinkm = { 1, 0, 0, 1, -0.35f * p->sink, p->sink };
    mat_t pelvis = mat_mul(mat_mul(mat_mul(root, sinkm), mat_rot(CH->piv_ground_x, CH->piv_ground_y, p->tip)),
                           mat_rot(CH->piv_pelvis_x, CH->piv_pelvis_y, p->waist));
    mat_t chest = mat_mul(pelvis, mat_rot(CH->piv_chest_x, CH->piv_chest_y, p->chest));
    out[B_ROOT] = root;
    out[B_PELVIS] = pelvis;
    out[B_CHEST] = chest;
    /* Enforce the head cap here too, so any direct pose (not just the
     * demo timeline) gets the same limit. */
    out[B_HEAD] = mat_mul(chest, mat_rot(CH->piv_neck_x, CH->piv_neck_y, clamp_head(p->head, p->sink, p->waist)));
    out[B_ARML] = mat_mul(chest, mat_rot(CH->piv_shl_x, CH->piv_shl_y, p->armL));
    out[B_ARMR] = mat_mul(chest, mat_rot(CH->piv_shr_x, CH->piv_shr_y, p->armR));
    /* Feet: each foot lifts straight off the floor by its pose lift
     * (capped at 5 px, so the shoe never leaves the leg it overlaps)
     * and steps a touch outward, so a lift reads as a step, not a
     * slide up the shin. Planted foot = root, unchanged. */
    float fl = clampf(p->footL, 0.0f, 5.0f), fr = clampf(p->footR, 0.0f, 5.0f);
    out[B_FOOTL] = mat_mul(root, (mat_t){ 1, 0, 0, 1, -0.4f * fl, -fl });
    out[B_FOOTR] = mat_mul(root, (mat_t){ 1, 0, 0, 1, 0.4f * fr, -fr });
}

static void paw_world(const pose2_t *p, int side, float *ox, float *oy)
{
    mat_t ms[B_COUNT];
    bone_mats(p, ms);
    if (side < 0) mat_apply(ms[B_ARML], CH->nub_l_x, CH->nub_l_y, ox, oy);
    else mat_apply(ms[B_ARMR], CH->nub_r_x, CH->nub_r_y, ox, oy);
}

/* ---------- prop (with a real toss between hands) ---------- */
static void draw_prop_rot(float cx, float cy, float ang, float sc)
{
    float co = cosf(ang), si = sinf(ang);
    int R = (int)(9.0f * sc);
    for (int y = -R; y <= R; y++) {
        for (int x = -R; x <= R; x++) {
            float lx = (x * co + y * si) / sc + 7.0f;    /* template centre (7,3) */
            float ly = (-x * si + y * co) / sc + 3.0f;
            int gx = (int)floorf(lx), gy = (int)floorf(ly);
            if (gx < 0 || gx >= 14 || gy < 0 || gy >= 6) continue;
            char c = CH->prop_rows[gy][gx];
            if (c == '.') continue;
            px(iround(cx + x), iround(cy + y), CH->prop_ch(c), M_NONE);
        }
    }
}

/* floor spot the left paw reaches at the full lean (computed once) */
static float s_prop_floor_x;
static void prop_floor_spot(void)
{
    static const rig_char_t *done_ch;
    if (done_ch == CH) return;
    done_ch = CH;
    pose2_t lean = pose2_at(6.8f);
    float x, y;
    paw_world(&lean, -1, &x, &y);
    s_prop_floor_x = x + 1.0f;
}

static void draw_prop(float t, const pose2_t *p)
{
    prop_floor_spot();
    const float sc = 1.4f;
    float lx, ly, rx, ry;
    if (t < 6.6f) {                       /* resting on the floor */
        draw_prop_rot(s_prop_floor_x, CH->floor_y - 4.0f, 0.0f, sc);
    } else if (t < 8.8f) {                /* held, left paw */
        paw_world(p, -1, &lx, &ly);
        draw_prop_rot(lx + 1.0f, ly + 7.0f, 0.0f, sc);
    } else if (t < 10.2f) {               /* THE TOSS: left -> right */
        pose2_t a = pose2_at(8.8f), b = pose2_at(10.2f);
        float ax, ay, bx, by;
        paw_world(&a, -1, &ax, &ay);
        paw_world(&b, 1, &bx, &by);
        float u = (t - 8.8f) / 1.4f;
        float x = ax + (bx - ax) * u;
        float y = ay + (by - ay) * u - sinf(u * 3.14159f) * 42.0f;
        draw_prop_rot(x + 1.0f, y + 7.0f, u * 3.14159f, sc);
    } else if (t < 13.0f) {               /* held, right paw */
        paw_world(p, 1, &rx, &ry);
        draw_prop_rot(rx - 1.0f, ry + 7.0f, 0.0f, sc);
    } else if (t < 13.7f) {               /* tossed back down to its spot */
        pose2_t a = pose2_at(13.0f);
        float ax, ay;
        paw_world(&a, 1, &ax, &ay);
        float u = (t - 13.0f) / 0.7f;
        float x = ax + (s_prop_floor_x - ax) * u;
        float y = ay + ((CH->floor_y - 4.0f) - ay) * u - sinf(u * 3.14159f) * 8.0f;
        draw_prop_rot(x, y + 7.0f * (1.0f - u), u * 1.57079f, sc);
    } else {
        draw_prop_rot(s_prop_floor_x, CH->floor_y - 4.0f, 0.0f, sc);
    }
}

/* ---------- face overlays (blink / happy) in the head frame ---------- */
static void stamp_head(const mat_t *mh, const char *const *rows, int nrows,
                       float ox, float oy, uint8_t fill, uint8_t alt)
{
    for (int rr = 0; rr < nrows; rr++)
        for (int cc = 0; rows[rr][cc]; cc++) {
            char ch = rows[rr][cc];
            if (ch == '.') continue;
            float x, y;
            mat_apply(*mh, ox + cc, oy + rr, &x, &y);
            px(iround(x), iround(y), ch == 'o' ? alt : fill, M_FACE);
        }
}
static void patch_head(const mat_t *mh, float cx, float cy, float hw, float hh)
{
    for (int y = (int)(cy - hh - 2); y <= (int)(cy + hh + 2); y++)
        for (int x = (int)(cx - hw - 2); x <= (int)(cx + hw + 2); x++) {
            float fx, fy;
            mat_apply(*mh, (float)x, (float)y, &fx, &fy);
            int X = iround(fx), Y = iround(fy);
            if ((unsigned)X < (unsigned)W && (unsigned)Y < (unsigned)H &&
                fabsf((float)x - cx) <= hw && fabsf((float)y - cy) <= hh)
                px(X, Y, (uint8_t)C_SKIN, M_FACE);
        }
}
static void draw_face2(const mat_t *mh, const pose2_t *p, float t, float mx, float my)
{
    bool blink = fmodf(t, 3.7f) > 3.55f;
    bool happy = p->face == 1;
    static const char *const SHUT[] = { "#..#", ".##." };
    static const char *const HAPEYE[] = { ".##.", "#..#" };
    static const char *const HAPEYE2[] = { ".####.", "##..##", "#....#" };
    static const char *const GRIN[] = { "#####", "#####", ".###." };
    if (!blink && !happy) return;
    if (happy && CH->big_happy_eyes) {
        patch_head(mh, CH->eye_l_x, CH->eye_l_y, 4.6f, 4.0f);
        patch_head(mh, CH->eye_r_x, CH->eye_r_y, 4.6f, 4.0f);
        stamp_head(mh, HAPEYE2, 3, CH->eye_l_x - 3.0f, CH->eye_l_y - 2.0f, (uint8_t)C_IRIS, (uint8_t)C_IRIS);
        stamp_head(mh, HAPEYE2, 3, CH->eye_r_x - 3.0f, CH->eye_r_y - 2.0f, (uint8_t)C_IRIS, (uint8_t)C_IRIS);
    } else {
        patch_head(mh, CH->eye_l_x, CH->eye_l_y, 3.4f, 3.0f);
        patch_head(mh, CH->eye_r_x, CH->eye_r_y, 3.4f, 3.0f);
        const char *const *eye = blink ? SHUT : HAPEYE;
        int er = blink ? 2 : 2;
        float eoy = blink ? 1.0f : 0.0f;
        stamp_head(mh, eye, er, CH->eye_l_x - 2.0f, CH->eye_l_y - 2.0f + eoy, (uint8_t)C_IRIS, (uint8_t)C_SHINE);
        stamp_head(mh, eye, er, CH->eye_r_x - 2.0f, CH->eye_r_y - 2.0f + eoy, (uint8_t)C_IRIS, (uint8_t)C_SHINE);
    }
    if (happy) {
        patch_head(mh, mx, my, 3.6f, 2.6f);
        stamp_head(mh, GRIN, 3, mx - 2.0f, my - 1.0f, (uint8_t)C_MOUTH, (uint8_t)C_MOUTH);
    }
}

/* --- Stage-4 enclosed-component fill (applied 2026-12-05, the owner's go) ---
 * Fills any remaining interior hole (mask-empty, fb==BG, not reachable from the
 * border through mask-empty cells) of size <=40 px and bbox <=14x14, with the
 * majority colour of its bordering figure pixels. Only ever touches enclosed
 * holes, never open background. Verified in the 2026-12-05 sweep copy:
 * 126/126 poses to 0 interior holes, demo loop to 0, rest identity unchanged. */
/* BBOX trim (v2): gap fill runs only inside the splatted figure bbox
 * (tracked in muse_pixel_render, expanded by 6). Outside the bbox there
 * are no figure pixels, so a mask-empty bbox-boundary cell is reachable
 * from the grid border, and the flood-fill seeding below is equivalent. */
static int s_gf_x0, s_gf_y0, s_gf_x1, s_gf_y1;
static void gapfill_enclosed(void)
{
    int bx0 = s_gf_x0, by0 = s_gf_y0, bx1 = s_gf_x1, by1 = s_gf_y1, nfig = 0;
    for (int y = by0; y <= by1; y++) for (int x = bx0; x <= bx1; x++) if (s_mask[y * W + x] != M_NONE) nfig++;
    if (!nfig) return;
    static unsigned char vis[256 * 160] EXT_RAM_BSS_ATTR;
    static unsigned char enc[256 * 160] EXT_RAM_BSS_ATTR;
    static unsigned char seen[256 * 160] EXT_RAM_BSS_ATTR;
    for (int y = by0; y <= by1; y++) {
        memset(&vis[y * W + bx0], 0, bx1 - bx0 + 1);
        memset(&enc[y * W + bx0], 0, bx1 - bx0 + 1);
        memset(&seen[y * W + bx0], 0, bx1 - bx0 + 1);
    }
    static int stack[256 * 160] EXT_RAM_BSS_ATTR;
    int sp = 0;
    for (int x = bx0; x <= bx1; x++) {
        if (s_mask[by0 * W + x] == M_NONE && !vis[by0 * W + x]) { vis[by0 * W + x] = 1; stack[sp++] = by0 * W + x; }
        int j = by1 * W + x;
        if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; }
    }
    for (int y = by0; y <= by1; y++) {
        int j = y * W + bx0;
        if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; }
        j = y * W + bx1;
        if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; }
    }
    const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
    while (sp > 0) { int cur = stack[--sp]; int cx = cur % W, cy = cur / W;
        for (int k = 0; k < 4; k++) { int nx = cx + dx[k], ny = cy + dy[k];
            if (nx < bx0 || nx > bx1 || ny < by0 || ny > by1) { continue; }
            int j = ny * W + nx;
            if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; } } }
    for (int y = by0; y <= by1; y++) for (int x = bx0; x <= bx1; x++) { int j = y * W + x;
        if (s_mask[j] == M_NONE && !vis[j] && s_fb[j] == C_BG) enc[j] = 1; }
    for (int y = by0; y <= by1; y++) for (int x = bx0; x <= bx1; x++) { int j = y * W + x;
        if (!enc[j] || seen[j]) continue;
        int cells[64]; int n = 0, x0 = x, x1 = x, y0 = y, y1 = y;
        sp = 0; stack[sp++] = j; seen[j] = 1;
        while (sp > 0 && n < 64) { int cur = stack[--sp]; int cx = cur % W, cy = cur / W;
            cells[n++] = cur; if (cx < x0) x0 = cx; if (cx > x1) x1 = cx; if (cy < y0) y0 = cy; if (cy > y1) y1 = cy;
            for (int k = 0; k < 4; k++) { int nx = cx + dx[k], ny = cy + dy[k];
                if (nx < bx0 || nx > bx1 || ny < by0 || ny > by1) { continue; }
                int nj = ny * W + nx;
                if (enc[nj] && !seen[nj]) { seen[nj] = 1; stack[sp++] = nj; } } }
        if (n > 40 || (x1 - x0) > 14 || (y1 - y0) > 14) continue;
        int cnt[C_COUNT] = {0};
        for (int i = 0; i < n; i++) { int cx = cells[i] % W, cy = cells[i] / W;
            for (int ddy = -1; ddy <= 1; ddy++) for (int ddx = -1; ddx <= 1; ddx++) {
                int nx = cx + ddx, ny = cy + ddy;
                if (nx < 0 || nx >= W || ny < 0 || ny >= H) { continue; }
                int nj = ny * W + nx;
                if (s_mask[nj] != M_NONE) cnt[s_fb[nj]]++; } }
        int best = 0; for (int c = 1; c < C_COUNT; c++) if (cnt[c] > cnt[best]) best = c;
        for (int i = 0; i < n; i++) px(cells[i] % W, cells[i] / W, (uint8_t)best, M_BODY);
    }
}

void rig_figure_stats(int *nfig,int *minx,int *miny,int *maxx,int *maxy){
    int n=0, x0=W, y0=H, x1=-1, y1=-1;
    for(int y=0;y<H;y++) for(int x=0;x<W;x++) if(s_mask[y*W+x]!=M_NONE){
        n++; if(x<x0)x0=x; if(x>x1)x1=x; if(y<y0)y0=y; if(y>y1)y1=y;
    }
    *nfig=n; *minx=x0; *miny=y0; *maxx=x1; *maxy=y1;
}
/* Census (2026-12-05, two metrics, both 4-connected flood from the border):
 *  INTERIOR holes (primary): mask==NONE, NOT reachable from the border through
 *    mask==NONE cells (floor/gun/sparkles are passable here - they are not figure),
 *    AND fb==C_BG (a prop-coloured pixel is solid on screen, not a hole).
 *    This is the figure-solidity metric: a hole inside the warped figure.
 *  VISIBLE pockets (secondary): fb==C_BG, NOT reachable through fb==C_BG cells.
 *    This counts what a viewer sees as enclosed black, including the under-body
 *    pocket sealed below by the floor line (y=152) - that pocket is negative
 *    space under the body, not a figure hole, so it is reported separately.
 *  Components listed are for the INTERIOR metric. Detail: "size@cx,cy[x0..x1,y0..y1];" */
int rig_census(int *out_enclosed,int *out_ncomp,int *out_max,char *detail,int dlen){
    int nfig,bx0,by0,bx1,by1;
    rig_figure_stats(&nfig,&bx0,&by0,&bx1,&by1);
    if(nfig==0){ *out_enclosed=0; *out_ncomp=0; *out_max=0; if(dlen>0) detail[0]=0; return 0; }
    static unsigned char visM[256*160] EXT_RAM_BSS_ATTR;
    static unsigned char visF[256*160] EXT_RAM_BSS_ATTR;
    static unsigned char enc[256*160] EXT_RAM_BSS_ATTR;
    memset(visM,0,sizeof(visM)); memset(visF,0,sizeof(visF)); memset(enc,0,sizeof(enc));
    static int stack[256*160] EXT_RAM_BSS_ATTR;
    const int dx[4]={1,-1,0,0}, dy[4]={0,0,1,-1};
    /* flood M: through mask==NONE ; flood F: through fb==C_BG */
    for(int pass=0;pass<2;pass++){
        int sp=0;
        unsigned char *vis = pass==0?visM:visF;
        for(int x=0;x<W;x++){
            int j0=x, j1=(H-1)*W+x;
            int e0 = pass==0 ? (s_mask[j0]==M_NONE) : (s_fb[j0]==C_BG);
            int e1 = pass==0 ? (s_mask[j1]==M_NONE) : (s_fb[j1]==C_BG);
            if(e0 && !vis[j0]){vis[j0]=1; stack[sp++]=j0;}
            if(e1 && !vis[j1]){vis[j1]=1; stack[sp++]=j1;}
        }
        for(int y=0;y<H;y++){
            int j0=y*W, j1=y*W+W-1;
            int e0 = pass==0 ? (s_mask[j0]==M_NONE) : (s_fb[j0]==C_BG);
            int e1 = pass==0 ? (s_mask[j1]==M_NONE) : (s_fb[j1]==C_BG);
            if(e0 && !vis[j0]){vis[j0]=1; stack[sp++]=j0;}
            if(e1 && !vis[j1]){vis[j1]=1; stack[sp++]=j1;}
        }
        while(sp>0){ int cur=stack[--sp]; int cx=cur%W, cy=cur/W;
            for(int k=0;k<4;k++){ int nx=cx+dx[k], ny=cy+dy[k]; if(nx<0||nx>=W||ny<0||ny>=H) continue; int j=ny*W+nx;
                int e = pass==0 ? (s_mask[j]==M_NONE) : (s_fb[j]==C_BG);
                if(e && !vis[j]){vis[j]=1; stack[sp++]=j;} } }
    }
    int enclosed=0, vis_enclosed=0;
    for(int y=by0;y<=by1;y++) for(int x=bx0;x<=bx1;x++){ int j=y*W+x;
        if(s_mask[j]==M_NONE && !visM[j] && s_fb[j]==C_BG){ enc[j]=1; enclosed++; }
        if(s_fb[j]==C_BG && !visF[j]) vis_enclosed++;
    }
    static unsigned char seen[256*160] EXT_RAM_BSS_ATTR;
    memset(seen,0,sizeof(seen));
    int ncomp=0, mx=0; int off=0; detail[0]=0;
    for(int y=by0;y<=by1 && ncomp<64;y++) for(int x=bx0;x<=bx1;x++){ int j=y*W+x; if(!enc[j]||seen[j]) continue;
        int sz=0, sx=0, sy=0, x0=x, x1=x, y0=y, y1=y; int sp=0; stack[sp++]=j; seen[j]=1;
        while(sp>0){ int cur=stack[--sp]; int cx=cur%W, cy=cur/W; sz++; sx+=cx; sy+=cy; if(cx<x0)x0=cx; if(cx>x1)x1=cx; if(cy<y0)y0=cy; if(cy>y1)y1=cy;
            for(int k=0;k<4;k++){ int nx=cx+dx[k], ny=cy+dy[k]; if(nx<bx0||nx>bx1||ny<by0||ny>by1) continue; int nj=ny*W+nx; if(enc[nj]&&!seen[nj]){seen[nj]=1; stack[sp++]=nj;} } }
        if(sz>mx) mx=sz;
        if(off<dlen-64){ off+=snprintf(detail+off,dlen-off,"%d@%d,%d[%d..%d,%d..%d];",sz,sx/sz,sy/sz,x0,x1,y0,y1); }
        ncomp++;
    }
    *out_enclosed=enclosed; *out_ncomp=ncomp; *out_max=mx;
    return vis_enclosed; /* secondary metric: visible enclosed black pixels */
}


/* Gap fill, factored out of the demo render so the figure-only
 * render below applies exactly the same three stages. */
static void gapfill_figure(void)
{
    /* Gap fill - forward splatting leaves three kinds of holes:
     * pinholes inside rotated rigid parts, 1-2 px cracks along blend
     * seams, and a notch at her side where a lifted arm used to sit
     * (the flat capture has no torso texture behind the arm). */
    if (s_gf_x0 > 6) s_gf_x0 -= 6; else s_gf_x0 = 1;
    if (s_gf_y0 > 6) s_gf_y0 -= 6; else s_gf_y0 = 1;
    if (s_gf_x1 < W - 7) s_gf_x1 += 6; else s_gf_x1 = W - 2;
    if (s_gf_y1 < H - 7) s_gf_y1 += 6; else s_gf_y1 = H - 2;
    for (int pass = 0; pass < 2; pass++)
        for (int y = s_gf_y0; y <= s_gf_y1; y++)
            for (int x = s_gf_x0; x <= s_gf_x1; x++) {
                if (s_mask[y * W + x] != M_NONE) continue;
                int cnt[C_COUNT] = { 0 };
                int tot = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        int j = (y + dy) * W + (x + dx);
                        if (s_mask[j] != M_NONE) { cnt[s_fb[j]]++; tot++; }
                    }
                if (tot >= 5) {
                    int best = 0;
                    for (int c = 1; c < C_COUNT; c++) if (cnt[c] > cnt[best]) best = c;
                    px(x, y, (uint8_t)best, M_BODY);
                }
            }
    /* row runs: short empty runs bracketed by figure = seam cracks */
    for (int y = s_gf_y0; y <= s_gf_y1; y++) {
        int x = s_gf_x0;
        while (x <= s_gf_x1) {
            if (s_mask[y * W + x] != M_NONE) { x++; continue; }
            int x0 = x;
            while (x <= s_gf_x1 && s_mask[y * W + x] == M_NONE) x++;
            int len = x - x0;
            if (len <= 3 && s_mask[y * W + x0 - 1] != M_NONE && s_mask[y * W + x] != M_NONE) {
                uint8_t cl = s_fb[y * W + x0 - 1], cr = s_fb[y * W + x];
                for (int k = x0; k < x; k++) px(k, y, (k - x0) * 2 < len ? cl : cr, M_BODY);
            }
        }
    }
    /* column runs: the arm notch - bracketed by suit colours above/below */
    for (int x = s_gf_x0; x <= s_gf_x1; x++) {
        int y = s_gf_y0;
        while (y <= s_gf_y1) {
            if (s_mask[y * W + x] != M_NONE) { y++; continue; }
            int y0 = y;
            while (y <= s_gf_y1 && s_mask[y * W + x] == M_NONE) y++;
            int len = y - y0;
            uint8_t ca = s_fb[(y0 - 1) * W + x], cb = s_fb[y * W + x];
            bool suit_a = ca == C_BD || ca == C_BM || ca == C_BH;
            bool suit_b = cb == C_BD || cb == C_BM || cb == C_BH;
            if (len <= 6 && s_mask[(y0 - 1) * W + x] != M_NONE && s_mask[y * W + x] != M_NONE && suit_a && suit_b)
                for (int k = y0; k < y; k++) px(x, k, C_BM, M_BODY);
        }
    }

}

/* ---------- render ---------- */
static void build_pal(void)
{
    static const rig_char_t *done_ch;
    if (done_ch == CH) return;
    done_ch = CH;
    for (int i = 0; i < C_COUNT; i++) {
        s_pal[i] = rgb565(CH->palette[i]);
        uint32_t c = CH->palette[i];
        s_pal_dim[i] = rgb565(((c >> 16 & 255) * 3 / 4) << 16 | ((c >> 8 & 255) * 3 / 4) << 8 | ((c & 255) * 3 / 4));
    }
}

uint32_t rig2_accent(muse_mode_t mode)
{
    (void)mode;
    return CH->accent;
}

void rig2_render_demo(const muse_pose_t *pose)
{
    build_pal();
    build_skin();
    memset(s_fb, C_BG, sizeof(s_fb));
    memset(s_mask, M_NONE, sizeof(s_mask));
    float t = fmodf(pose->t, 14.0f);
    pose2_t p = pose2_at(t);
    if (t > 10.4f && t < 12.2f) p.armL += sinf((t - 10.4f) * 9.0f) * 0.35f;   /* wave */
    if (t > 12.25f && t < 12.95f) p.dy -= sinf((t - 12.25f) / 0.7f * 3.14159f) * 3.0f;   /* stretch hop */
    mat_t ms[B_COUNT];
    bone_mats(&p, ms);

    /* floor + shadow */
    float shx, shy;
    mat_apply(ms[B_ROOT], CH->piv_ground_x, CH->piv_ground_y, &shx, &shy);
    for (int x = 0; x < W; x++) {
        px(x, (int)CH->floor_y, (uint8_t)C_OUT2, M_NONE);
        px(x, (int)CH->floor_y + 1, (uint8_t)C_SHADOW, M_NONE);
    }
    for (int y = -2; y <= 2; y++)
        for (int x = -26; x <= 26; x++) {
            float d = (x * x) / (26.0f * 26.0f) + (y * y) / 4.0f;
            if (d < 1.0f) px(iround(shx) + x, (int)CH->floor_y + 2 + y, (uint8_t)C_SHADOW, M_NONE);
        }

    bool tossing = t >= 8.8f && t < 10.2f;
    if (tossing) draw_prop(t, &p);   /* flight passes behind her head */

    /* splat the captured texture through the skin */
    s_gf_x0 = W; s_gf_y0 = H; s_gf_x1 = -1; s_gf_y1 = -1;
    for (int ty = 0; ty < CH->rest_h; ty++) {
        for (int tx = 0; tx < CH->rest_w; tx++) {
            int i = ty * CH->rest_w + tx;
            uint8_t m = CH->rest_msk[i];
            if (m == M_NONE) continue;
            float sx = tx + CH->rest_ox, sy = ty + CH->rest_oy;
            float ax, ay;
            mat_apply(ms[s_boneA[i]], sx, sy, &ax, &ay);
            if (s_wB[i]) {
                float bx, by, w = s_wB[i] / 255.0f;
                mat_apply(ms[s_boneB[i]], sx, sy, &bx, &by);
                ax += (bx - ax) * w;
                ay += (by - ay) * w;
            }
            int ix = iround(ax), iy = iround(ay);
            if (ix < s_gf_x0) s_gf_x0 = ix;
            if (ix > s_gf_x1) s_gf_x1 = ix;
            if (iy < s_gf_y0) s_gf_y0 = iy;
            if (iy > s_gf_y1) s_gf_y1 = iy;
            px(ix, iy, CH->rest_idx[i], m);
        }
    }
    gapfill_figure();
    gapfill_enclosed();

    draw_face2(&ms[B_HEAD], &p, t, CH->mouth_x, CH->mouth_y);   /* grin at the character’s measured mouth (the owner 2026-12-07) */

    /* grab sparkles */
    if (t > 6.3f && t < 7.5f) {
        float gx, gy;
        paw_world(&p, -1, &gx, &gy);
        static const int SP[4][2] = { { -8, -4 }, { 6, -7 }, { -3, -10 }, { 9, 0 } };
        for (int k = 0; k < 4; k++) {
            int X = iround(gx) + SP[k][0], Y = iround(gy) + SP[k][1];
            px(X, Y, (uint8_t)C_SPK, M_NONE);
            px(X - 1, Y, (uint8_t)C_SPK, M_NONE);
            px(X + 1, Y, (uint8_t)C_SPK, M_NONE);
            px(X, Y - 1, (uint8_t)C_SPK, M_NONE);
            px(X, Y + 1, (uint8_t)C_SPK, M_NONE);
        }
    }
    if (!tossing) draw_prop(t, &p);
}


/* ---------- figure-only render (template path) ----------
 * Same splat + gap fill + face overlays as the demo, but no floor line,
 * shadow, prop, grab sparkles or demo timeline: the caller supplies the
 * pose (the cycle timeline drives it) and the template composites the
 * 256x160 index framebuffer 2:1 into its own 128x80 grid. */
static float s_mouth_x = 128.0f, s_mouth_y = 95.5f;
static const rig_char_t *s_mouth_ch;
static void mouth_spot(void)
{
    if (s_mouth_ch == CH) return;
    s_mouth_ch = CH;
    double sx = 0, sy = 0;
    int n = 0;
    for (int ty = 0; ty < CH->rest_h; ty++)
        for (int tx = 0; tx < CH->rest_w; tx++) {
            int i = ty * CH->rest_w + tx;
            if (CH->rest_msk[i] != M_NONE && CH->rest_idx[i] == C_MOUTH) {
                sx += tx + CH->rest_ox;
                sy += ty + CH->rest_oy;
                n++;
            }
        }
    if (n) {
        s_mouth_x = (float)(sx / n);
        s_mouth_y = (float)(sy / n);
    } else {
        /* No C_MOUTH pixels in the capture (Sketchy: baked grin,
         * C_MOUTH is her tint fill and the happy stamp is parked in
         * plain forehead fill at mouth_x/mouth_y). Fall back to the
         * character's own spot, never a hardcoded mouth position:
         * patching at (128, 95.5) would erase the centre of her
         * baked grin. Characters with C_MOUTH pixels (Mapupu, girl,
         * Ana) never take this branch. */
        s_mouth_x = CH->mouth_x;
        s_mouth_y = CH->mouth_y;
    }
}

void rig2_render_pose(const pose2_t *p, float t, int happy)
{
    build_pal();
    build_skin();
    mouth_spot();
    memset(s_fb, C_BG, sizeof(s_fb));
    memset(s_mask, M_NONE, sizeof(s_mask));
    pose2_t q = *p;
    q.face = happy;
    mat_t ms[B_COUNT];
    bone_mats(&q, ms);

    /* splat the captured texture through the skin (same as the demo) */
    s_gf_x0 = W; s_gf_y0 = H; s_gf_x1 = -1; s_gf_y1 = -1;
    for (int ty = 0; ty < CH->rest_h; ty++) {
        for (int tx = 0; tx < CH->rest_w; tx++) {
            int i = ty * CH->rest_w + tx;
            uint8_t m = CH->rest_msk[i];
            if (m == M_NONE) continue;
            float sx = tx + CH->rest_ox, sy = ty + CH->rest_oy;
            float ax, ay;
            mat_apply(ms[s_boneA[i]], sx, sy, &ax, &ay);
            if (s_wB[i]) {
                float bx, by, w = s_wB[i] / 255.0f;
                mat_apply(ms[s_boneB[i]], sx, sy, &bx, &by);
                ax += (bx - ax) * w;
                ay += (by - ay) * w;
            }
            int ix = iround(ax), iy = iround(ay);
            if (ix < s_gf_x0) s_gf_x0 = ix;
            if (ix > s_gf_x1) s_gf_x1 = ix;
            if (iy < s_gf_y0) s_gf_y0 = iy;
            if (iy > s_gf_y1) s_gf_y1 = iy;
            px(ix, iy, CH->rest_idx[i], m);
        }
    }
    gapfill_figure();
    gapfill_enclosed();
    draw_face2(&ms[B_HEAD], &q, t, s_mouth_x, s_mouth_y);
}

const uint8_t *rig2_fb(void) { return s_fb; }
const uint8_t *rig2_mask(void) { return s_mask; }

void rig2_marks(const pose2_t *p, rig2_marks_t *m)
{
    build_skin();
    mat_t ms[B_COUNT];
    bone_mats(p, ms);
    mat_apply(ms[B_CHEST], CH->piv_neck_x, CH->piv_neck_y, &m->neck_x, &m->neck_y);
    mat_apply(ms[B_CHEST], CH->piv_chest_x, CH->piv_chest_y, &m->chest_x, &m->chest_y);
    mat_apply(ms[B_PELVIS], CH->piv_pelvis_x, CH->piv_pelvis_y, &m->pelvis_x, &m->pelvis_y);
    mat_apply(ms[B_ROOT], CH->piv_ground_x, CH->piv_ground_y, &m->ground_x, &m->ground_y);
    mat_apply(ms[B_HEAD], CH->eye_l_x, CH->eye_l_y, &m->eye_lx, &m->eye_ly);
    mat_apply(ms[B_HEAD], CH->eye_r_x, CH->eye_r_y, &m->eye_rx, &m->eye_ry);
    mat_apply(ms[B_ARML], CH->nub_l_x, CH->nub_l_y, &m->paw_lx, &m->paw_ly);
    mat_apply(ms[B_ARMR], CH->nub_r_x, CH->nub_r_y, &m->paw_rx, &m->paw_ry);
}

void rig2_face_geom(rig2_face_t *g)
{
    float top = 1e9f, x0 = 1e9f, x1 = -1e9f, rtop = 1e9f;
    for (int ty = 0; ty < CH->rest_h; ty++) {
        for (int tx = 0; tx < CH->rest_w; tx++) {
            int i = ty * CH->rest_w + tx;
            uint8_t m = CH->rest_msk[i];
            if (m == M_NONE) continue;
            float sx = tx + CH->rest_ox, sy = ty + CH->rest_oy;
            if (sy < rtop) rtop = sy;
            if (m == M_FACE) {
                if (sy < top) top = sy;
                if (sx < x0) x0 = sx;
                if (sx > x1) x1 = sx;
            }
        }
    }
    mouth_spot();
    g->face_top = top;
    g->face_hw = (x1 - x0) * 0.5f;
    g->mouth_x = s_mouth_x;
    g->mouth_y = s_mouth_y;
    g->rest_top = rtop;
}

#define MAP_MAX 512
static uint16_t s_map[MAP_MAX];
static int s_size;
void rig2_set_size(int px_px)
{
    s_size = px_px < MAP_MAX ? px_px : MAP_MAX;
    bool grid = s_size >= 3 * W;
    for (int i = 0; i < s_size; i++) {
        int cell = i * W / s_size;
        bool edge = grid && (i + 1) * W / s_size != cell;
        s_map[i] = (uint16_t)(cell | (edge ? 0x100 : 0));
    }
}
void rig2_scale(uint16_t *dst, int stride_px, int x0, int x1, int y0, int y1)
{
    int n = x1 - x0 + 1;
    const uint16_t *xmap = &s_map[x0];
    const uint16_t *prev = NULL;
    uint16_t prev_m = 0;
    for (int y = y0; y <= y1; y++, dst += stride_px) {
        uint16_t m = s_map[y];
        if (prev && m == prev_m) {
            memcpy(dst, prev, n * sizeof(uint16_t));
            continue;
        }
        const uint8_t *row = &s_fb[(m & 0xff) * W];
        if (m & 0x100) {
            for (int i = 0; i < n; i++) dst[i] = s_pal_dim[row[xmap[i] & 0xff]];
        } else {
            for (int i = 0; i < n; i++) {
                uint16_t xm = xmap[i];
                uint8_t c = row[xm & 0xff];
                dst[i] = xm & 0x100 ? s_pal_dim[c] : s_pal[c];
            }
        }
        prev = dst;
        prev_m = m;
    }
}
