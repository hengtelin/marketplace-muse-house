"""Transform Rig2 v5 (muse_pixel_rig2.c) into the generic rig_engine.c.
Character-specific data (palette, rest texture, pivots, bands, prop) is
removed and replaced by lookups on the active rig_char_t (CH).
Run: python3 make_engine.py
"""
import pathlib, re  # os/sys imported below for RIG2_SRC
import os, sys
_src = os.environ.get('RIG2_SRC') or (sys.argv[1] if len(sys.argv)>1 else '')
if not _src:
    raise SystemExit('make_engine.py regenerates rig_engine.c from the original Rig2 v5 source (muse_pixel_rig2.c), which is NOT in this kit. Pass its path: RIG2_SRC=/path/to/muse_pixel_rig2.c python3 make_engine.py  (the shipped rig_engine.c is already generated; you do not need this to add a character.)')
src = pathlib.Path(_src).read_text()

# --- header: replace Rig2 preamble with generic preamble, include rig.h ---
src = src.replace('#include "muse_pixel.h"', '#include "rig.h"', 1)
src = re.sub(r'/\*\n \* muse_pixel_rig2\.c.*?At the neutral pose the output is pixel-identical to the capture\.\n \*/',
'''/*
 * rig_engine.c - generic capture-driven body engine.
 *
 * Any character works here: the engine only knows a rest capture
 * (palette indices + part mask), landmarks measured off that capture,
 * and a prop template. All of that lives in the character's rig_char_t
 * (see rig.h / char_*.c). The warp, skinning, gap fill and head cap
 * below are character-agnostic — swap the character, keep the engine.
 *
 * At the neutral pose the output is pixel-identical to the capture.
 */''', src, flags=re.S)

# --- palette enum + FIXED: drop, engine uses CH->palette ---
src = src.replace('enum { M_NONE, M_BODY, M_ARM, M_FOOT, M_FACE, M_EAR };\n', '', 1)
src = re.sub(r'enum \{\n    C_BG.*?C_COUNT,\n\};\n', '', src, flags=re.S)
src = re.sub(r'static const uint32_t FIXED\[C_COUNT\] = \{.*?\n\};\n', '', src, flags=re.S)
src = src.replace('''static uint16_t s_pal[C_COUNT], s_pal_dim[C_COUNT];''',
'''static const rig_char_t *CH;
void rig_set_character(const rig_char_t *ch) { CH = ch; }
const rig_char_t *rig_character(void) { return CH; }

static uint16_t s_pal[C_COUNT], s_pal_dim[C_COUNT];''')

# --- pivots / eyes / nubs / floor: drop defines, use CH ---
src = re.sub(r'#define GY 152.*?\n', '', src)
src = re.sub(r'/\* ---------- skeleton derived from the captured shape.*?\*/\n#define PIV_GROUND_X.*?#define EYE_R_Y 89\.0f\n',
             '/* ---------- skeleton: pivots come from the character ---------- */\n', src, flags=re.S)
# bone arrays: size to max rest texture (256x160 stage)
src = src.replace('static uint8_t s_boneA[REST_W * REST_H];',
                  'static uint8_t s_boneA[256 * 160];')
src = src.replace('static uint8_t s_boneB[REST_W * REST_H];',
                  'static uint8_t s_boneB[256 * 160];')
src = src.replace('static uint8_t s_wB[REST_W * REST_H];   /* 0..255 weight of bone B */',
                  'static uint8_t s_wB[256 * 160];   /* 0..255 weight of bone B */')

# --- build_skin: rest texture + bands from CH ---
src = src.replace('''    for (int ty = 0; ty < REST_H; ty++) {
        for (int tx = 0; tx < REST_W; tx++) {
            int i = ty * REST_W + tx;
            uint8_t m = REST_MSK[i];
            if (m == M_NONE) { s_boneA[i] = B_ROOT; continue; }
            float sx = tx + REST_OX, sy = ty + REST_OY;''',
'''    for (int ty = 0; ty < CH->rest_h; ty++) {
        for (int tx = 0; tx < CH->rest_w; tx++) {
            int i = ty * CH->rest_w + tx;
            uint8_t m = CH->rest_msk[i];
            if (m == M_NONE) { s_boneA[i] = B_ROOT; continue; }
            float sx = tx + CH->rest_ox, sy = ty + CH->rest_oy;''')
src = src.replace('''            } else {   /* M_BODY: bands down the spine */
                if (sy <= 90.0f) a = B_HEAD;
                else if (sy < 102.0f) { a = B_CHEST; b = B_HEAD; w = smooth01((102.0f - sy) / 12.0f); }
                else if (sy <= 110.0f) a = B_CHEST;
                else if (sy < 122.0f) { a = B_CHEST; b = B_PELVIS; w = smooth01((sy - 110.0f) / 12.0f); }
                else if (sy <= 128.0f) a = B_PELVIS;
                else if (sy < 146.0f) { a = B_PELVIS; b = B_ROOT; w = smooth01((sy - 128.0f) / 18.0f); }
                else a = B_ROOT;
            }''',
'''            } else {   /* M_BODY: bands down the spine (from the character) */
                if (sy <= CH->band_head_end) a = B_HEAD;
                else if (sy < CH->band_chest_head_end) { a = B_CHEST; b = B_HEAD; w = smooth01((CH->band_chest_head_end - sy) / (CH->band_chest_head_end - CH->band_head_end)); }
                else if (sy <= CH->band_chest_end) a = B_CHEST;
                else if (sy < CH->band_pelvis_blend_end) { a = B_CHEST; b = B_PELVIS; w = smooth01((sy - CH->band_chest_end) / (CH->band_pelvis_blend_end - CH->band_chest_end)); }
                else if (sy <= CH->band_pelvis_end) a = B_PELVIS;
                else if (sy < CH->band_root_blend_end) { a = B_PELVIS; b = B_ROOT; w = smooth01((sy - CH->band_pelvis_end) / (CH->band_root_blend_end - CH->band_pelvis_end)); }
                else a = B_ROOT;
            }''')

# --- floor Y: global, before pivot names are rewritten ---
src = src.replace('GY - 4.0f', 'CH->floor_y - 4.0f')
src = src.replace('px(x, GY,', 'px(x, (int)CH->floor_y,')
src = src.replace('px(x, GY + 1,', 'px(x, (int)CH->floor_y + 1,')
src = src.replace('GY + 2 + y', '(int)CH->floor_y + 2 + y')

# --- bone_mats pivots ---
for name, field in [
    ('PIV_GROUND_X', 'piv_ground_x'), ('PIV_GROUND_Y', 'piv_ground_y'),
    ('PIV_PELVIS_X', 'piv_pelvis_x'), ('PIV_PELVIS_Y', 'piv_pelvis_y'),
    ('PIV_CHEST_X', 'piv_chest_x'), ('PIV_CHEST_Y', 'piv_chest_y'),
    ('PIV_NECK_X', 'piv_neck_x'), ('PIV_NECK_Y', 'piv_neck_y'),
    ('PIV_SHL_X', 'piv_shl_x'), ('PIV_SHL_Y', 'piv_shl_y'),
    ('PIV_SHR_X', 'piv_shr_x'), ('PIV_SHR_Y', 'piv_shr_y'),
]:
    src = src.replace(name, f'CH->{field}')
src = src.replace('mat_apply(ms[B_ARML], NUB_L_X, NUB_L_Y, ox, oy)',
                  'mat_apply(ms[B_ARML], CH->nub_l_x, CH->nub_l_y, ox, oy)')
src = src.replace('mat_apply(ms[B_ARMR], NUB_R_X, NUB_R_Y, ox, oy)',
                  'mat_apply(ms[B_ARMR], CH->nub_r_x, CH->nub_r_y, ox, oy)')

# --- prop: gun -> generic prop from CH ---
_a = src.index('/* ---------- gun prop')
_b = src.index('static void draw_gun_rot')
src = src[:_a] + '/* ---------- prop (with a real toss between hands) ---------- */\n' + src[_b:]
src = src.replace('gun_floor_spot', 'prop_floor_spot')
src = src.replace('static void draw_gun_rot(float cx, float cy, float ang, float sc)',
                  'static void draw_prop_rot(float cx, float cy, float ang, float sc)')
src = src.replace('''            char c = GUN2[gy][gx];
            if (c == '.') continue;
            px(iround(cx + x), iround(cy + y), gun_ch(c), M_NONE);''',
'''            char c = CH->prop_rows[gy][gx];
            if (c == '.') continue;
            px(iround(cx + x), iround(cy + y), CH->prop_ch(c), M_NONE);''')
src = src.replace('draw_gun_rot', 'draw_prop_rot')
src = src.replace('draw_gun(', 'draw_prop(')
src = src.replace('static void draw_gun(float t, const pose2_t *p)',
                  'static void draw_prop(float t, const pose2_t *p)')
src = src.replace('s_gun_floor_x', 's_prop_floor_x')
src = src.replace('/* floor spot the left paw reaches at the full lean (computed once) */',
                  '/* floor spot the left paw reaches at the full lean (computed once) */')
# prop floor spot comment mentions gun — keep, it is generic enough; fix the toss comment
src = src.replace('draw_gun_rot(s_gun_floor_x', 'draw_prop_rot(s_prop_floor_x')
# the draw_prop body still references GY in a few places
src = src.replace('GY - 4.0f', 'CH->floor_y - 4.0f')
src = src.replace('((GY - 4.0f) - ay)', '((CH->floor_y - 4.0f) - ay)')
src = src.replace('(s_gun_floor_x - ax)', '(s_prop_floor_x - ax)')

# --- face overlays: eyes from CH ---
src = src.replace('EYE_L_X', 'CH->eye_l_x').replace('EYE_R_X', 'CH->eye_r_x')
src = src.replace('EYE_L_Y', 'CH->eye_l_y').replace('EYE_R_Y', 'CH->eye_r_y')

# --- render: floor, palette, splat, accent ---
src = src.replace('''uint32_t muse_pixel_accent(muse_mode_t mode)
{
    (void)mode;
    return 0x3a63c8;
}''',
'''uint32_t muse_pixel_accent(muse_mode_t mode)
{
    (void)mode;
    return CH->accent;
}''')
src = src.replace('''    for (int i = 0; i < C_COUNT; i++) {
        s_pal[i] = rgb565(FIXED[i]);
        uint32_t c = FIXED[i];''',
'''    for (int i = 0; i < C_COUNT; i++) {
        s_pal[i] = rgb565(CH->palette[i]);
        uint32_t c = CH->palette[i];''')
src = src.replace('''    float shx, shy;
    mat_apply(ms[B_ROOT], PIV_GROUND_X, PIV_GROUND_Y, &shx, &shy);
    for (int x = 0; x < W; x++) {
        px(x, GY, (uint8_t)C_OUT2, M_NONE);
        px(x, GY + 1, (uint8_t)C_SHADOW, M_NONE);
    }''',
'''    float shx, shy;
    mat_apply(ms[B_ROOT], CH->piv_ground_x, CH->piv_ground_y, &shx, &shy);
    for (int x = 0; x < W; x++) {
        px(x, (int)CH->floor_y, (uint8_t)C_OUT2, M_NONE);
        px(x, (int)CH->floor_y + 1, (uint8_t)C_SHADOW, M_NONE);
    }''')
src = src.replace('''        for (int x = -26; x <= 26; x++) {
            float d = (x * x) / (26.0f * 26.0f) + (y * y) / 4.0f;
            if (d < 1.0f) px(iround(shx) + x, GY + 2 + y, (uint8_t)C_SHADOW, M_NONE);
        }''',
'''        for (int x = -26; x <= 26; x++) {
            float d = (x * x) / (26.0f * 26.0f) + (y * y) / 4.0f;
            if (d < 1.0f) px(iround(shx) + x, (int)CH->floor_y + 2 + y, (uint8_t)C_SHADOW, M_NONE);
        }''')
src = src.replace('''    for (int ty = 0; ty < REST_H; ty++) {
        for (int tx = 0; tx < REST_W; tx++) {
            int i = ty * REST_W + tx;
            uint8_t m = REST_MSK[i];
            if (m == M_NONE) continue;
            float sx = tx + REST_OX, sy = ty + REST_OY;''',
'''    for (int ty = 0; ty < CH->rest_h; ty++) {
        for (int tx = 0; tx < CH->rest_w; tx++) {
            int i = ty * CH->rest_w + tx;
            uint8_t m = CH->rest_msk[i];
            if (m == M_NONE) continue;
            float sx = tx + CH->rest_ox, sy = ty + CH->rest_oy;''')
src = src.replace('''            px(iround(ax), iround(ay), REST_IDX[i], m);''',
'''            px(iround(ax), iround(ay), CH->rest_idx[i], m);''')

# --- rest_shape include: remove, character files supply the texture ---
src = src.replace('#include "rest_shape.h"\n', '')
src = src.replace('#include <string.h>', '#include <string.h>\n#include <stdio.h>', 1)


# --- solidity census (from the sweep harness): add rig_census() to the engine ---
_sweep_path = os.environ.get('RIG2_SWEEP_SRC','')
if not _sweep_path:
    raise SystemExit('Also needs the pose-sweep census source: RIG2_SWEEP_SRC=/path/to/muse_pixel_rig2_sweep.c (not in kit).')
_sweep = pathlib.Path(_sweep_path).read_text()
_a = _sweep.index('/* Census (2026-12-05')
_b = _sweep.index('static pose2_t pose2_at', _a)
_census = _sweep[_a:_b].replace('rig2_census', 'rig_census')
_hs = _sweep.index('void rig2_figure_stats')
_he = _sweep.index('/* Census', _hs)
_fig = _sweep[_hs:_he].replace('rig2_figure_stats', 'rig_figure_stats')
_census = _census.replace('rig2_figure_stats', 'rig_figure_stats')
src = src.replace('/* ---------- render ---------- */', _fig + _census + '\n/* ---------- render ---------- */', 1)

# --- feet that lift (owner, 2026-12-07) ---
# M_FOOT pixels used to bind to B_ROOT (planted): both feet stayed glued
# to the floor while she danced. They are their own bones now, driven by
# pose footL/footR (lift in rig px, 0 = planted).
src = src.replace('enum { B_ROOT, B_PELVIS, B_CHEST, B_HEAD, B_ARML, B_ARMR, B_COUNT };',
                  'enum { B_ROOT, B_PELVIS, B_CHEST, B_HEAD, B_ARML, B_ARMR, B_FOOTL, B_FOOTR, B_COUNT };', 1)
src = src.replace('''            } else if (m == M_FOOT) {
                a = B_ROOT;
            }''',
'''            } else if (m == M_FOOT) {
                /* Feet are their own bones now: a foot lifts off the
                 * floor while the other stays planted, so she steps /
                 * taps when she dances. Left shoe is left of centre. */
                a = sx < 128.0f ? B_FOOTL : B_FOOTR;
            }''', 1)
src = src.replace('''typedef struct {
    float tip, dy, waist, chest, head, armL, armR, sink;
    int face;   /* 0 normal, 1 happy */
} pose2_t;''',
'''typedef struct {
    float tip, dy, waist, chest, head, armL, armR, sink;
    int face;   /* 0 normal, 1 happy */
    float footL, footR;   /* foot lift off the floor, rig px (0 = planted) */
} pose2_t;''', 1)
# demo timeline: alternating step-taps through the happy section
src = src.replace("{ 8.6f,  { -0.04f, 0, 0.02f, 0.02f, 0, 0.55f, 0.10f, 0, 1 } },        /* up, gun in left paw */",
                  "{ 8.6f,  { -0.04f, 0, 0.02f, 0.02f, 0, 0.55f, 0.10f, 0, 1, 4.0f, 0.0f } },        /* up, gun in left paw */", 1)
src = src.replace("{ 10.2f, { 0, 0, 0, 0, 0, 0.10f, -1.00f, 0, 1 } },                    /* catch pose, right paw up */",
                  "{ 10.2f, { 0, 0, 0, 0, 0, 0.10f, -1.00f, 0, 1, 0.0f, 4.0f } },                    /* catch pose, right paw up */", 1)
src = src.replace("{ 11.8f, { 0, 0, 0, 0, 0, 1.20f, -0.30f, 0, 1 } },                    /* wave (left), gun in right */",
                  "{ 11.8f, { 0, 0, 0, 0, 0, 1.20f, -0.30f, 0, 1, 4.0f, 0.0f } },                    /* wave (left), gun in right */", 1)
src = src.replace("{ 12.6f, { 0, -2.0f, 0, 0, -0.05f, 2.30f, -2.30f, 0, 1 } },           /* stretch */",
                  "{ 12.6f, { 0, -2.0f, 0, 0, -0.05f, 2.30f, -2.30f, 0, 1, 0.0f, 4.0f } },           /* stretch */", 1)
src = src.replace("            r.sink = A->sink + (B->sink - A->sink) * u;\n",
                  "            r.sink = A->sink + (B->sink - A->sink) * u;\n            r.footL = A->footL + (B->footL - A->footL) * u;\n            r.footR = A->footR + (B->footR - A->footR) * u;\n", 1)
src = src.replace('''    out[B_ARML] = mat_mul(chest, mat_rot(CH->piv_shl_x, CH->piv_shl_y, p->armL));
    out[B_ARMR] = mat_mul(chest, mat_rot(CH->piv_shr_x, CH->piv_shr_y, p->armR));''',
'''    out[B_ARML] = mat_mul(chest, mat_rot(CH->piv_shl_x, CH->piv_shl_y, p->armL));
    out[B_ARMR] = mat_mul(chest, mat_rot(CH->piv_shr_x, CH->piv_shr_y, p->armR));
    /* Feet: each foot lifts straight off the floor by its pose lift
     * (capped at 5 px, so the shoe never leaves the leg it overlaps)
     * and steps a touch outward, so a lift reads as a step, not a
     * slide up the shin. Planted foot = root, unchanged. */
    float fl = clampf(p->footL, 0.0f, 5.0f), fr = clampf(p->footR, 0.0f, 5.0f);
    out[B_FOOTL] = mat_mul(root, (mat_t){ 1, 0, 0, 1, -0.4f * fl, -fl });
    out[B_FOOTR] = mat_mul(root, (mat_t){ 1, 0, 0, 1, 0.4f * fr, -fr });''', 1)

# --- big happy eyes (owner, 2026-12-07) ---
# The old 4x2 happy-eye stamp was barely readable at 512x320. Characters
# with big_happy_eyes (the girl) get a 6x3 arch in iris colour only, no
# white dot; everyone else keeps the classic stamp, so Mapupu's demo
# stays byte-identical. (Named HAPEYE2: the sanity check below bans the
# substring 'EYE_'.)
src = src.replace('''    static const char *const HAPEYE[] = { ".##.", "#..#" };''',
'''    static const char *const HAPEYE[] = { ".##.", "#..#" };
    static const char *const HAPEYE2[] = { ".####.", "##..##", "#....#" };''', 1)
src = src.replace('''    if (!blink && !happy) return;
    patch_head(mh, CH->eye_l_x, CH->eye_l_y, 3.4f, 3.0f);
    patch_head(mh, CH->eye_r_x, CH->eye_r_y, 3.4f, 3.0f);
    const char *const *eye = blink ? SHUT : HAPEYE;
    int er = blink ? 2 : 2;
    float eoy = blink ? 1.0f : 0.0f;
    stamp_head(mh, eye, er, CH->eye_l_x - 2.0f, CH->eye_l_y - 2.0f + eoy, (uint8_t)C_IRIS, (uint8_t)C_SHINE);
    stamp_head(mh, eye, er, CH->eye_r_x - 2.0f, CH->eye_r_y - 2.0f + eoy, (uint8_t)C_IRIS, (uint8_t)C_SHINE);''',
'''    if (!blink && !happy) return;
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
    }''', 1)

# --- grin position from the character (owner, 2026-12-07) ---
# The grin was stamped at Mapupu's hardcoded mouth (128, 95.5); the girl's
# mouth sits at y~91.3, so her grin landed ~4px low and her own mouth
# showed above it. Mouth now comes from CH; Mapupu keeps 95.5, so her
# demo stays byte-identical.
src = src.replace('''        patch_head(mh, 128.0f, 95.5f, 3.6f, 2.6f);
        stamp_head(mh, GRIN, 3, 128.0f - 2.0f, 94.5f, (uint8_t)C_MOUTH, (uint8_t)C_MOUTH);''',
'''        patch_head(mh, CH->mouth_x, CH->mouth_y, 3.6f, 2.6f);
        stamp_head(mh, GRIN, 3, CH->mouth_x - 2.0f, CH->mouth_y - 1.0f, (uint8_t)C_MOUTH, (uint8_t)C_MOUTH);''', 1)

# --- KEYS2: explicit footL/footR initializers (IDF -Werror) ---
# pose2_t gained footL/footR but 9 of 13 KEYS2 entries omit them, which
# trips -Werror=missing-field-initializers in the IDF build. The missing
# fields are zero anyway, so this changes nothing at runtime.
_a = src.index('static const key2_t KEYS2[] = {')
_b = src.index('};', _a)
_keys = src[_a:_b]
_keys, _nkeys = re.subn(r'\{ ((?:-?[0-9]+\.?[0-9]*f?, ){8}-?[0-9]+\.?[0-9]*f?) \}',
                        lambda m: '{ ' + m.group(1) + ', 0.0f, 0.0f }', _keys)
assert _nkeys == 9, f'KEYS2 foot initializers: expected 9, got {_nkeys}'
src = src[:_a] + _keys + src[_b:]

# --- v2 bbox-restricted gap fill (bench 2026-12-08) ---
# The as-is engine spends ~85% of its frame time in the stage-1 gap fill
# (2 passes over the full 256x160 grid). Restricting every gap-fill pass
# to the splatted figure bbox (+6 px) is pixel-identical (bench: 0 hash
# diffs, 24/24 poses) and takes the device estimate from ~100-120 ms to
# ~11-20 ms/frame. Carried from rig2-bench/make_variants.py v2, with two
# fixes the bench copy needed: (1) the row/column outer while loops are
# bounded to the bbox too, or a run reaching the bbox edge never advances
# and the loop hangs forever; (2) the bbox-tracking ifs are one per line,
# or -Wmisleading-indentation trips IDF -Werror. The bbox-expand lines
# sit INSIDE the gap-fill block (after its comment) so the template's
# make_rig_cycle_engine.py, which factors this block into gapfill_figure(),
# carries them into the figure-only render as well.
src = src.replace('''static void gapfill_enclosed(void)
{''',
'''/* BBOX trim (v2): gap fill runs only inside the splatted figure bbox
 * (tracked in muse_pixel_render, expanded by 6). Outside the bbox there
 * are no figure pixels, so a mask-empty bbox-boundary cell is reachable
 * from the grid border, and the flood-fill seeding below is equivalent. */
static int s_gf_x0, s_gf_y0, s_gf_x1, s_gf_y1;
static void gapfill_enclosed(void)
{''', 1)
src = src.replace('''    /* splat the captured texture through the skin */''',
'''    /* splat the captured texture through the skin */
    s_gf_x0 = W; s_gf_y0 = H; s_gf_x1 = -1; s_gf_y1 = -1;''', 1)
src = src.replace('''            px(iround(ax), iround(ay), CH->rest_idx[i], m);''',
'''            int ix = iround(ax), iy = iround(ay);
            if (ix < s_gf_x0) s_gf_x0 = ix;
            if (ix > s_gf_x1) s_gf_x1 = ix;
            if (iy < s_gf_y0) s_gf_y0 = iy;
            if (iy > s_gf_y1) s_gf_y1 = iy;
            px(ix, iy, CH->rest_idx[i], m);''', 1)
src = src.replace('''     * (the flat capture has no torso texture behind the arm). */
''',
'''     * (the flat capture has no torso texture behind the arm). */
    if (s_gf_x0 > 6) s_gf_x0 -= 6; else s_gf_x0 = 1;
    if (s_gf_y0 > 6) s_gf_y0 -= 6; else s_gf_y0 = 1;
    if (s_gf_x1 < W - 7) s_gf_x1 += 6; else s_gf_x1 = W - 2;
    if (s_gf_y1 < H - 7) s_gf_y1 += 6; else s_gf_y1 = H - 2;
''', 1)
src = src.replace('''    for (int pass = 0; pass < 2; pass++)
        for (int y = 1; y < H - 1; y++)
            for (int x = 1; x < W - 1; x++) {''',
'''    for (int pass = 0; pass < 2; pass++)
        for (int y = s_gf_y0; y <= s_gf_y1; y++)
            for (int x = s_gf_x0; x <= s_gf_x1; x++) {''', 1)
src = src.replace('''    for (int y = 1; y < H - 1; y++) {
        int x = 1;
        while (x < W - 1) {''',
'''    for (int y = s_gf_y0; y <= s_gf_y1; y++) {
        int x = s_gf_x0;
        while (x <= s_gf_x1) {''', 1)
src = src.replace('''            while (x < W - 1 && s_mask[y * W + x] == M_NONE) x++;''',
'''            while (x <= s_gf_x1 && s_mask[y * W + x] == M_NONE) x++;''', 1)
src = src.replace('''    for (int x = 1; x < W - 1; x++) {
        int y = 1;
        while (y < H - 1) {''',
'''    for (int x = s_gf_x0; x <= s_gf_x1; x++) {
        int y = s_gf_y0;
        while (y <= s_gf_y1) {''', 1)
src = src.replace('''            while (y < H - 1 && s_mask[y * W + x] == M_NONE) y++;''',
'''            while (y <= s_gf_y1 && s_mask[y * W + x] == M_NONE) y++;''', 1)
src = src.replace('''    int bx0 = W, by0 = H, bx1 = -1, by1 = -1, nfig = 0;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (s_mask[y * W + x] != M_NONE) {
        nfig++; if (x < bx0) bx0 = x; if (x > bx1) bx1 = x; if (y < by0) by0 = y; if (y > by1) by1 = y;
    }
    if (!nfig) return;
    static unsigned char vis[256 * 160], enc[256 * 160], seen[256 * 160];
    memset(vis, 0, sizeof(vis)); memset(enc, 0, sizeof(enc)); memset(seen, 0, sizeof(seen));''',
'''    int bx0 = s_gf_x0, by0 = s_gf_y0, bx1 = s_gf_x1, by1 = s_gf_y1, nfig = 0;
    for (int y = by0; y <= by1; y++) for (int x = bx0; x <= bx1; x++) if (s_mask[y * W + x] != M_NONE) nfig++;
    if (!nfig) return;
    static unsigned char vis[256 * 160], enc[256 * 160], seen[256 * 160];
    for (int y = by0; y <= by1; y++) {
        memset(&vis[y * W + bx0], 0, bx1 - bx0 + 1);
        memset(&enc[y * W + bx0], 0, bx1 - bx0 + 1);
        memset(&seen[y * W + bx0], 0, bx1 - bx0 + 1);
    }''', 1)
src = src.replace('''    for (int x = 0; x < W; x++) {
        if (s_mask[x] == M_NONE && !vis[x]) { vis[x] = 1; stack[sp++] = x; }
        int j = (H - 1) * W + x;
        if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; }
    }
    for (int y = 0; y < H; y++) {
        int j = y * W;
        if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; }
        j = y * W + W - 1;
        if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; }
    }''',
'''    for (int x = bx0; x <= bx1; x++) {
        if (s_mask[by0 * W + x] == M_NONE && !vis[by0 * W + x]) { vis[by0 * W + x] = 1; stack[sp++] = by0 * W + x; }
        int j = by1 * W + x;
        if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; }
    }
    for (int y = by0; y <= by1; y++) {
        int j = y * W + bx0;
        if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; }
        j = y * W + bx1;
        if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; }
    }''', 1)
src = src.replace('''    while (sp > 0) { int cur = stack[--sp]; int cx = cur % W, cy = cur / W;
        for (int k = 0; k < 4; k++) { int nx = cx + dx[k], ny = cy + dy[k];
            if (nx < 0 || nx >= W || ny < 0 || ny >= H) { continue; }
            int j = ny * W + nx;
            if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; } } }''',
'''    while (sp > 0) { int cur = stack[--sp]; int cx = cur % W, cy = cur / W;
        for (int k = 0; k < 4; k++) { int nx = cx + dx[k], ny = cy + dy[k];
            if (nx < bx0 || nx > bx1 || ny < by0 || ny > by1) { continue; }
            int j = ny * W + nx;
            if (s_mask[j] == M_NONE && !vis[j]) { vis[j] = 1; stack[sp++] = j; } } }''', 1)

# --- per-character rebuild of cached tables (lean-mismatch root cause, 2026-12-08) ---
# build_skin / build_pal / prop_floor_spot each cached once per process
# (static bool done). The QEMU harness rendered mapupu then girl in one
# process, so the girl got mapupu's skin/palette/prop spot — that was the
# whole host-vs-QEMU lean mismatch (1430 vs 1645 px), not a float-lib
# difference. The template generator used to rewrite these guards; the
# fix now lives here so every consumer of rig_engine.c gets it, including
# the firmware's Settings picker (which switches characters at runtime).
# build_skin keeps the comment the template generator used, so the
# template's rig_cycle_engine.c regenerates byte-identical.
_n_done = src.count('    static bool done;\n    if (done) return;\n    done = true;')
assert _n_done == 3, f'expected 3 done-guards, got {_n_done}'
src = src.replace('''static void build_skin(void)
{
    static bool done;
    if (done) return;
    done = true;''',
'''static void build_skin(void)
{
    /* Rebuild when the character changes (the original cached once
     * per process; this binary renders both characters). */
    static const rig_char_t *done_ch;
    if (done_ch == CH) return;
    done_ch = CH;''', 1)
src = src.replace('''static void build_pal(void)
{
    static bool done;
    if (done) return;
    done = true;''',
'''static void build_pal(void)
{
    static const rig_char_t *done_ch;
    if (done_ch == CH) return;
    done_ch = CH;''', 1)
src = src.replace('''static void prop_floor_spot(void)
{
    static bool done;
    if (done) return;
    done = true;''',
'''static void prop_floor_spot(void)
{
    static const rig_char_t *done_ch;
    if (done_ch == CH) return;
    done_ch = CH;''', 1)

# sanity: no Mapupu-specific identifiers left in the engine
for bad in ['REST_', 'FIXED', 'PIV_', 'NUB_', 'EYE_', 'GUN', 'gun_', 'GY']:
    assert bad not in src, f"leftover {bad}"
    # note: 'GY' check is substring-safe enough here; GUN/gun_ already handled
pathlib.Path(__file__).resolve().with_name('rig_engine.c').write_text(src)
print('wrote rig_engine.c', len(src), 'bytes')
