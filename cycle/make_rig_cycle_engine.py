#!/usr/bin/env python3
"""Generate rig_cycle_engine.c from engine/rig_engine.c.

The Rig2 engine is shared with rig-generic, but the template needs a
figure-only entry point (explicit pose, no floor/prop/sparkles) and must
not link the engine's muse_pixel_* symbols (the template defines those
itself on a 128x80 stage; the engine works on 256x160). So the template
carries a local copy with these mechanical changes, all applied here so
the copy can be regenerated and diffed:

  - muse_pixel_render -> rig2_render_demo (demo timeline untouched:
    same KEYS2, wave/stretch extras, floor, prop, face overlays, so
    gate (b) can compare it against the original frame by frame)
  - muse_pixel_accent/set_size/scale -> rig2_accent/set_size/scale
  - pose2_t/key2_t move to rig_cycle.h (shared with the template)
  - build_pal/build_skin/prop_floor_spot re-run when the character
    changes (the original caches once per process; the template binary
    renders both characters in separate runs, but the gates share one)
  - the 3-stage gap fill is factored into gapfill_figure(), called
    identically by the demo render and the new figure-only render
  - draw_face2 takes its grin position as a parameter: the demo passes
    the character's mouth_x/mouth_y, while rig2_render_pose() passes
    the C_MOUTH centroid measured off the active character's rest
    capture (the girl's mouth sits 4 px higher than Mapupu's; the
    hardcoded spot lands on her chin). A capture with no C_MOUTH
    pixels (baked-grin characters: stamp parked in plain fill at
    mouth_x/mouth_y) falls back to that parked spot — the old
    hardcoded (128, 95.5) fallback would have patched tint over the
    centre of her baked grin on every happy cycle frame.
  - new: rig2_render_pose(), rig2_fb/mask(), rig2_marks(),
    rig2_face_geom()

Run: python3 make_rig_cycle_engine.py
"""
import pathlib

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'engine' / 'rig_engine.c'
DST = HERE / 'rig_cycle_engine.c'

src = SRC.read_text()


def rep(old, new, count=1):
    global src
    assert src.count(old) == count, f'expected {count}x, found {src.count(old)}x: {old[:80]!r}'
    src = src.replace(old, new, count)


# --- header: provenance -------------------------------------------------
old_head = src[src.index('/*\n * rig_engine.c'):src.index('#include "rig.h"')]
new_head = '''/*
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
'''
src = src.replace(old_head, new_head, 1)

# --- includes ------------------------------------------------------------
rep('#include "rig.h"',
    '#include "rig.h"\n#include "rig_cycle.h"', 1)

# --- PSRAM placement (firmware) ------------------------------------------
# The engine's big statics are ~492 KB at 256x160 -- far more than the
# S3's internal SRAM can hold once IDF/LVGL/audio take their share.
# They must live in the 8 MB octal PSRAM. The sdkconfig flag
# CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY only creates the
# .ext_ram.bss section; it does NOT move plain .bss there -- each
# static needs EXT_RAM_BSS_ATTR (IDF v6, attribute after the
# declarator). Guarded so the same generated file still builds on host
# (gates), where the macro is empty. (Bench 2026-12-08: the v0 link
# failed with .dram0.bss overflowed by 196,864 B until annotated.)
rep('#include "rig_cycle.h"',
    '''#include "rig_cycle.h"
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#else
#define EXT_RAM_BSS_ATTR
#endif''', 1)


def repn(old, new, count):
    global src
    assert src.count(old) == count, f'expected {count}x, found {src.count(old)}x: {old[:80]!r}'
    src = src.replace(old, new, count)


# render-path buffers (256x160): framebuffer, mask, bone tables
repn('static uint8_t s_fb[W * H];', 'static uint8_t s_fb[W * H] EXT_RAM_BSS_ATTR;', 1)
repn('static uint8_t s_mask[W * H];', 'static uint8_t s_mask[W * H] EXT_RAM_BSS_ATTR;', 1)
repn('static uint8_t s_boneA[256 * 160];', 'static uint8_t s_boneA[256 * 160] EXT_RAM_BSS_ATTR;', 1)
repn('static uint8_t s_boneB[256 * 160];', 'static uint8_t s_boneB[256 * 160] EXT_RAM_BSS_ATTR;', 1)
repn('static uint8_t s_wB[256 * 160];   /* 0..255 weight of bone B */',
     'static uint8_t s_wB[256 * 160] EXT_RAM_BSS_ATTR;   /* 0..255 weight of bone B */', 1)
# gapfill_enclosed flood arrays (split: one attribute per declarator)
repn('static unsigned char vis[256 * 160], enc[256 * 160], seen[256 * 160];',
     '''static unsigned char vis[256 * 160] EXT_RAM_BSS_ATTR;
    static unsigned char enc[256 * 160] EXT_RAM_BSS_ATTR;
    static unsigned char seen[256 * 160] EXT_RAM_BSS_ATTR;''', 1)
repn('static int stack[256 * 160];', 'static int stack[256 * 160] EXT_RAM_BSS_ATTR;', 1)
repn('static int stack[256*160];', 'static int stack[256*160] EXT_RAM_BSS_ATTR;', 1)
# rig_census flood arrays (census is GC'd out of the firmware build, but
# annotate anyway so a future reference cannot overflow internal .bss)
repn('static unsigned char visM[256*160], visF[256*160], enc[256*160];',
     '''static unsigned char visM[256*160] EXT_RAM_BSS_ATTR;
    static unsigned char visF[256*160] EXT_RAM_BSS_ATTR;
    static unsigned char enc[256*160] EXT_RAM_BSS_ATTR;''', 1)
repn('static unsigned char seen[256*160];', 'static unsigned char seen[256*160] EXT_RAM_BSS_ATTR;', 1)

# --- pose types move to rig_cycle.h --------------------------------------
rep('''/* ---------- demo pose ---------- */
typedef struct {
    float tip, dy, waist, chest, head, armL, armR, sink;
    int face;   /* 0 normal, 1 happy */
    float footL, footR;   /* foot lift off the floor, rig px (0 = planted) */
} pose2_t;

typedef struct { float t; pose2_t p; } key2_t;
''',
    '/* ---------- demo pose ---------- */\n/* pose2_t/key2_t live in rig_cycle.h now (shared with the template). */\n', 1)

# --- renames (avoid link clashes with the template's muse_pixel_*) -------
rep('uint32_t muse_pixel_accent(muse_mode_t mode)', 'uint32_t rig2_accent(muse_mode_t mode)', 1)
rep('void muse_pixel_render(const muse_pose_t *pose)', 'void rig2_render_demo(const muse_pose_t *pose)', 1)
rep('void muse_pixel_set_size(int px_px)', 'void rig2_set_size(int px_px)', 1)
rep('void muse_pixel_scale(uint16_t *dst, int stride_px, int x0, int x1, int y0, int y1)',
    'void rig2_scale(uint16_t *dst, int stride_px, int x0, int x1, int y0, int y1)', 1)

# --- per-character rebuild of cached tables ------------------------------
# The done_ch fix lives in engine/make_engine.py now (the source
# already carries per-character guards in build_skin/build_pal/
# prop_floor_spot). Assert it is present here so a regression in the
# source fails loudly instead of silently shipping a stale-skin engine.
# (This used to rewrite `static bool done` guards in this file; the
# rewrite moved upstream so every rig_engine.c consumer gets it.)
assert src.count('    static const rig_char_t *done_ch;\n    if (done_ch == CH) return;\n    done_ch = CH;') == 3, \
    'expected 3 done_ch guards in rig_engine.c'

# --- draw_face2: grin position as a parameter -----------------------------
rep('static void draw_face2(const mat_t *mh, const pose2_t *p, float t)',
    'static void draw_face2(const mat_t *mh, const pose2_t *p, float t, float mx, float my)', 1)
rep('''    if (happy) {
        patch_head(mh, CH->mouth_x, CH->mouth_y, 3.6f, 2.6f);
        stamp_head(mh, GRIN, 3, CH->mouth_x - 2.0f, CH->mouth_y - 1.0f, (uint8_t)C_MOUTH, (uint8_t)C_MOUTH);
    }''',
    '''    if (happy) {
        patch_head(mh, mx, my, 3.6f, 2.6f);
        stamp_head(mh, GRIN, 3, mx - 2.0f, my - 1.0f, (uint8_t)C_MOUTH, (uint8_t)C_MOUTH);
    }''', 1)
rep('    draw_face2(&ms[B_HEAD], &p, t);',
    '    draw_face2(&ms[B_HEAD], &p, t, CH->mouth_x, CH->mouth_y);   /* grin at the character\u2019s measured mouth (owner, 2026-12-07) */', 1)

# --- factor the 3-stage gap fill out of the demo render -------------------
gap_start = src.index('    /* Gap fill - forward splatting leaves three kinds of holes:')
gap_end = src.index('    gapfill_enclosed();', gap_start)
gap_block = src[gap_start:gap_end]
assert 'row runs' in gap_block and 'column runs' in gap_block
gap_fn = '''/* Gap fill, factored out of the demo render so the figure-only
 * render below applies exactly the same three stages. */
static void gapfill_figure(void)
{
''' + gap_block.replace('    /* Gap fill', '    /* Gap fill', 1) + '''}
'''
gap_fn = '''/* Gap fill, factored out of the demo render so the figure-only
 * render below applies exactly the same three stages. */
static void gapfill_figure(void)
{
''' + gap_block + '''}
'''
src = src[:gap_start] + '    gapfill_figure();\n' + src[gap_end:]
# insert the factored function just before the render section
anchor = '/* ---------- render ---------- */'
assert anchor in src
src = src.replace(anchor, gap_fn + '\n' + anchor, 1)

# --- new figure-only API, appended after rig2_render_demo -----------------
# Find the end of rig2_render_demo: it ends right before "#define MAP_MAX 512"
marker = '#define MAP_MAX 512'
assert marker in src
api = r'''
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
        /* No C_MOUTH pixels in the capture (baked grin,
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
            px(iround(ax), iround(ay), CH->rest_idx[i], m);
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

'''
# --- bbox tracking in rig2_render_pose's splat (v2 trim) ---
# The figure-only render has its own splat loop (appended above), so it
# needs the same bbox reset + tracking as the demo render, or
# gapfill_figure() would run on a stale bbox. (The expand lines live
# inside gapfill_figure() itself, factored out of the demo render.)
_api_old = api
api = api.replace('''    /* splat the captured texture through the skin (same as the demo) */''',
'''    /* splat the captured texture through the skin (same as the demo) */
    s_gf_x0 = W; s_gf_y0 = H; s_gf_x1 = -1; s_gf_y1 = -1;''', 1)
assert api != _api_old, 'rig2_render_pose splat reset anchor not found'
_api_old = api
api = api.replace('''            px(iround(ax), iround(ay), CH->rest_idx[i], m);''',
'''            int ix = iround(ax), iy = iround(ay);
            if (ix < s_gf_x0) s_gf_x0 = ix;
            if (ix > s_gf_x1) s_gf_x1 = ix;
            if (iy < s_gf_y0) s_gf_y0 = iy;
            if (iy > s_gf_y1) s_gf_y1 = iy;
            px(ix, iy, CH->rest_idx[i], m);''', 1)
assert api != _api_old, 'rig2_render_pose splat tracking anchor not found'

src = src.replace(marker, api + marker, 1)

DST.write_text(src)
print('wrote', DST, len(src), 'bytes')
