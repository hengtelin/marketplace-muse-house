#!/usr/bin/env python3
"""Apply the character-template hooks to muse_pixel_template.c.

Derived from the Oct 18 merged renderer (not in kit). Every edit is guarded: the pattern must match
exactly the expected number of times or the script aborts with no write.
For the Mapupu character every hook must be a no-op, so the template
renders pixel-identical to the shipped firmware cycle.
"""
import sys

import os
PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'muse_pixel_template.c')
# NOTE: this script documents how the template hooks were derived from the
# original merged renderer, which is NOT in this kit. The shipped
# muse_pixel_template.c already has every hook applied; do not re-run this
# against it (the guarded patterns will not match).
src = open(PATH).read()

def rep(old, new, count=1):
    global src
    n = src.count(old)
    assert n == count, f'pattern found {n}x, expected {count}x:\n{old[:120]!r}'
    src = src.replace(old, new)

# --- 1. Header: character interface; palette enum moves to cycle_char.h ---
rep('''/*
 * Mapupu — the blue bunny — as the gadget
 * avatar: a royal-blue bunny hood with two tall ears (deep-blue inner ears)
 * and a little green sprout on top, a cream face panel, small dark bead
 * eyes, a
 * tiny red nose, a plain open smile, and pink blush cheeks. Blue
 * body suit, stubby arms, two little feet. Cheerful and a bit mischievous.
 * The animation machinery (breathing, blinks, gaze, listening / thinking /
 * speaking faces, the happy hop with hearts) is the stock renderer's,
 * re-bodied; only the look is Mapupu's.
 */

#include "muse_pixel.h"
''', '''/*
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
''')

rep('''enum {
    C_BG = 0,
    C_OUT,       /* outline */
    C_OUT2,      /* soft outline where the hood tucks around the face */
    C_BD,        /* fur dark */
    C_BM,        /* fur mid */
    C_BL,        /* fur light */
    C_BH,        /* fur highlight */
    C_RIM,       /* state-tinted rim light */
    C_SKIND,     /* face panel shade */
    C_SKIN,
    C_SKINL,
    C_IRIS,      /* pupil */
    C_IRISB,     /* blue iris */
    C_SHINE,
    C_BROW,
    C_BLUSH,
    C_BLUSHD,
    C_MOUTH,
    C_TONGUE,
    C_NOSE,      /* tiny red nose */
    C_LEAF,      /* the sprout on top */
    C_G0,        /* state glow ramp, bright ... */
    C_G1,
    C_G2,
    C_G3,        /* ... deep */
    C_AURA1,
    C_AURA2,
    C_SPK,
    C_ACC,
    C_SHADOW,
    C_HEART,
    C_WHITE,
    C_COUNT,
};
''', '''/* Palette role enum lives in cycle_char.h now (it is the character
 * interface). The FIXED[] table below is gone: the character carries its
 * own palette (cycle_char_t.palette). */
static const cycle_char_t *CH;
void cycle_set_character(const cycle_char_t *ch) { CH = ch; }
const cycle_char_t *cycle_character(void) { return CH; }
''')

# --- 2. Drop the FIXED[] table (Mapupu's colours now live in char_mapupu_cycle.c) ---
rep('''/* Royal-blue bunny suit and a cream face. */
static const uint32_t FIXED[C_COUNT] = {
    [C_BG] = 0x000000,
    [C_OUT] = 0x1e2c4e,
    [C_OUT2] = 0x24458f,
    [C_BD] = 0x2b4fa4,
    [C_BM] = 0x3a63c8,
    [C_BL] = 0x5b84dd,
    [C_BH] = 0x93b5f2,
    [C_SKIND] = 0xeec39b,
    [C_SKIN] = 0xffdfba,
    [C_SKINL] = 0xfff0da,
    [C_IRIS] = 0x101c38,
    [C_IRISB] = 0x2f7de1,
    [C_SHINE] = 0xffffff,
    [C_BROW] = 0x2a4a8f,
    [C_BLUSH] = 0xf6a49b,
    [C_BLUSHD] = 0xef8a80,
    [C_MOUTH] = 0x4a1f1c,
    [C_TONGUE] = 0xef7186,   /* tongue pink; MARIO/SLUG scenes override per-frame */
    [C_NOSE] = 0xe23a30,
    [C_LEAF] = 0x4caf6d,
    [C_SHADOW] = 0x16101f,
    [C_HEART] = 0xff4f8b,   /* heart pink; MARIO/SLUG scenes override per-frame */
    [C_WHITE] = 0xffffff,
};
''', '''/* No FIXED[] here any more: the character's palette (CH->palette)
 * replaces it. Mapupu's table is in char_mapupu_cycle.c, verbatim. */
''')

# --- 3. update_palette: character palette + scene override for C_BD/C_BL/C_BH ---
rep('''    rgb_t pal[C_COUNT];
    for (int i = 0; i < C_COUNT; i++) {
        pal[i] = hex_rgb(FIXED[i]);
    }
    if (s_scene_pal == 1) {   /* MARIO scene colours */
        pal[C_TONGUE] = hex_rgb(0xffc800);
        pal[C_HEART] = hex_rgb(0xc84c0c);
    } else if (s_scene_pal == 2) {   /* SLUG scene colours */
        pal[C_TONGUE] = hex_rgb(0xffd23e);
        pal[C_HEART] = hex_rgb(0xe8641c);
    }
''', '''    rgb_t pal[C_COUNT];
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
''')

# --- 3b. fur(): 2-tone fur for scene_flat characters while a scene plays ---
rep('''    int32_t lv = l + (((b - ONE / 2) * QF(0.2f)) >> Q) + ((streak * QF(0.22f)) >> Q);
    if (r2 > QF(0.86f) && ((nx * QF(0.6f) + ny * QF(0.8f)) >> Q) > QF(0.72f) && b < QF(0.4f)) {
        return C_RIM;
    }
''', '''    int32_t lv = l + (((b - ONE / 2) * QF(0.2f)) >> Q) + ((streak * QF(0.22f)) >> Q);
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
''')

# --- 3c. draw_avatar chin tuck: dark maroon, not C_BD, for scene_flat
# characters in scenes (C_BD is the tank hull there). ---
rep('''                    /* Fur darkens where it tucks around the face. */
                    if (ff < QF(1.75f) && (ff < QF(1.3f) || b < ((QF(1.75f) - ff) * QF(1.4f)) >> Q)) {
                        px(x, y, ff < QF(1.3f) ? C_OUT2 : C_BD);
                    } else {
''', '''                    /* Fur darkens where it tucks around the face. */
                    if (ff < QF(1.75f) && (ff < QF(1.3f) || b < ((QF(1.75f) - ff) * QF(1.4f)) >> Q)) {
                        /* C_BD is the tank hull in scenes: for a
                         * scene_flat character there it would paint
                         * the chin shadow blue — use dark maroon. */
                        uint8_t tuck = (s_scene_pal != 0 && CH->scene_flat) ? C_MOUTH : C_BD;
                        px(x, y, ff < QF(1.3f) ? C_OUT2 : tuck);
                    } else {
''')

# --- 4. draw_avatar: head hook — ears (Mapupu) or bob back hair (girl) ---
rep('''    /* Mapupu's long ears: tall thin ellipses on top of the hood, tips
     * leaning slightly outward. They ride the hood (they are placed from
     * its centre and top), so bob, squash and hop move them too. */
    limb_q_t ear_q[2];
    {
        const limb_t ears[2] = {
            { j->cx - j->a * 0.48f, j->cy - j->b - 4.5f, -0.12f },
            { j->cx + j->a * 0.48f, j->cy - j->b - 4.5f,  0.12f },
        };
        for (int i = 0; i < 2; i++) {
            limb_setup(&ears[i], 3.4f, 8.5f, &ear_q[i]);
        }
    }
''', '''    /* Head top, behind the hood: Mapupu's long ears (tall thin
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
''')

# --- 5. draw_avatar face branch: bangs for the bob ---
# The face branch paints the cream panel where ff <= ONE. Insert the
# bangs test first: the top sliver of the face panel becomes hair.
rep('''                if (ff <= ONE) {
                    s_mask[y * W + x] = M_FACE;
                    int32_t fv = row.fv, fv1 = fv + QF(0.15f);
''', '''                if (ff <= ONE) {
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
''')

# --- 6. draw_avatar body branch: above-face + side hair for the bob ---
rep('''                } else {
                    s_mask[y * W + x] = M_BODY;
                    /* Fur darkens where it tucks around the face. */
''', '''                } else {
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
''')

# --- 7. draw_avatar feet: black shoes for the bob ---
rep('''            for (int f = 0; f < 2; f++) {
                if (in_limb(&foot_q[f], fx, fy, &lx, &ly)) {
                    s_mask[y * W + x] = M_FOOT;
                    px(x, y, ly < -QF(0.2f) ? C_BM : C_BD);
                    break;
                }
            }
''', '''            for (int f = 0; f < 2; f++) {
                if (in_limb(&foot_q[f], fx, fy, &lx, &ly)) {
                    s_mask[y * W + x] = M_FOOT;
                    px(x, y, CH->head == HEAD_BOB ? C_SHADOW
                             : ly < -QF(0.2f) ? C_BM : C_BD);
                    break;
                }
            }
''')

# --- 8. draw_avatar ear painting: solid hair for the bob, inner ear for Mapupu ---
rep('''            if (ear) {
                s_mask[y * W + x] = M_EAR;
                if (abs(elx) < QF(0.42f) && ely > -QF(0.72f) && ely < QF(0.55f)) {
                    px(x, y, C_BD);   /* inner ear: deep blue */
                } else {
                    px(x, y, fur((elx * QF(0.85f)) >> Q, (ely * QF(0.8f)) >> Q, x, y, ox, oy));
                }
            }
''', '''            if (ear) {
                s_mask[y * W + x] = M_EAR;
                if (CH->head == HEAD_BOB) {
                    px(x, y, C_SHADOW);   /* bob back hair: solid near-black */
                } else if (abs(elx) < QF(0.42f) && ely > -QF(0.72f) && ely < QF(0.55f)) {
                    px(x, y, C_BD);   /* inner ear: deep blue */
                } else {
                    px(x, y, fur((elx * QF(0.85f)) >> Q, (ely * QF(0.8f)) >> Q, x, y, ox, oy));
                }
            }
''')

# --- 9. Belly badge: Mapupu only ---
rep('''    /* A white Facebook Marketplace storefront badge on the belly: awning
     * with a scalloped fringe, shop walls, a centre door post and a base. */
    {
''', '''    /* A white Facebook Marketplace storefront badge on the belly: awning
     * with a scalloped fringe, shop walls, a centre door post and a base.
     * Mapupu only — a shop on a dress makes no sense. */
    if (CH->badge) {
''')

# --- 10. Sprout: Mapupu only ---
rep('''    /* The little green sprout on top of the hood, between the ears. */
    {
''', '''    /* The little green sprout on top of the hood, between the ears.
     * Mapupu only. */
    if (CH->sprout) {
''')

# --- 11. Nose stamp: Mapupu only ---
rep('''    /* Mapupu's tiny red nose, with the mouth just below it. */
    {
''', '''    /* Mapupu's tiny red nose, with the mouth just below it.
     * Mapupu only. */
    if (CH->nose) {
''')

# --- 12. Cowboy hat: skip M_EAR pixels only with ears (Mapupu). With a
# bob the hat sits on top of the hair, so it must paint over it. ---
rep('''                for (int k = 0; k < 2; k++)
                    if (s_mask[(yy + k) * W + hx + xx] != M_EAR) px(hx + xx, yy + k, k ? C_SKIND : C_SKIN);
''', '''                for (int k = 0; k < 2; k++)
                    if (!CH->hat_skip_ear || s_mask[(yy + k) * W + hx + xx] != M_EAR) px(hx + xx, yy + k, k ? C_SKIND : C_SKIN);
''')
rep('''                for (int xx = -6; xx <= 6; xx++) {
                    if (s_mask[yy * W + hx + xx] == M_EAR) continue;
                    px(hx + xx, yy, yy >= hy + 1 ? C_NOSE : C_SKIN);
                }
''', '''                for (int xx = -6; xx <= 6; xx++) {
                    if (CH->hat_skip_ear && s_mask[yy * W + hx + xx] == M_EAR) continue;
                    px(hx + xx, yy, yy >= hy + 1 ? C_NOSE : C_SKIN);
                }
''')

# --- 13. Rock afro: Mapupu only (a puffy afro over a black bob is a blob) ---
rep('''        /* afro: a big puffy cluster across the top of the hood,
         * wrapped around the ears, not over them */
        {
''', '''        /* afro: a big puffy cluster across the top of the hood,
         * wrapped around the ears, not over them. Mapupu only — the
         * girl keeps her bob, plus the sunglasses and mic below. */
        if (CH->afro) {
''')

# --- 14. Scene sprites: mini frames + floor item come from the character ---
rep('draw_sprite(MINI_A, 12, 14, 30.0f, (float)GT, 2.0f - 1.0f * u);',
    'draw_sprite(CH->mini_a, 12, 14, 30.0f, (float)GT, 2.0f - 1.0f * u);')
rep('draw_sprite(MINI_A, 12, 14, 52.0f, (float)GT, 2.0f - 1.0f * u);',
    'draw_sprite(CH->mini_a, 12, 14, 52.0f, (float)GT, 2.0f - 1.0f * u);')
rep('draw_sprite(MINI_A, 12, 14, herx, (float)GT, 1.0f + 1.0f * u);',
    'draw_sprite(CH->mini_a, 12, 14, herx, (float)GT, 1.0f + 1.0f * u);', count=2)
rep("const char *const *spr = (int)(mt * 11.0f) % 2 == 0 ? MINI_B : MINI_A;",
    "const char *const *spr = (int)(mt * 11.0f) % 2 == 0 ? CH->mini_b : CH->mini_a;", count=2)
rep("const char *const *spr = (jy > 1.5f || (int)(mt * 11.0f) % 2 == 0) ? MINI_B : MINI_A;",
    "const char *const *spr = (jy > 1.5f || (int)(mt * 11.0f) % 2 == 0) ? CH->mini_b : CH->mini_a;", count=2)
rep('draw_sprite(GUN_ITEM, 9, 4, 32.0f, (float)GT, 1.5f);',
    'draw_sprite(CH->floor_item, 9, 4, 32.0f, (float)GT, 1.5f);')
rep('draw_sprite(GUN_ITEM, 9, 4, 34.0f, 62.0f, 1.5f);',
    'draw_sprite(CH->floor_item, 9, 4, 34.0f, 62.0f, 1.5f);')

# --- 15. fire_fx: the hand prop — gun (Mapupu) or flower (girl) ---
rep('''static void fire_fx(float herx, float feet, float mt, int firing)
{
    int mz = (int)herx + 12, my = (int)feet - 8;
    /* the gun itself */
    srect((int)herx + 6, (int)feet - 9, 6, 2, (uint8_t)C_OUT);
    srect((int)herx + 6, (int)feet - 7, 2, 2, (uint8_t)C_OUT);
''', '''static void fire_fx(float herx, float feet, float mt, int firing)
{
    int mz = (int)herx + 12, my = (int)feet - 8;
    if (CH->floor_item_is_flower) {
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
''')

# --- 16. Remove the now-unused MINI_A/MINI_B/GUN_ITEM tables (they live in
# the character files now). Keep the other scene sprites untouched. ---
for name in ('MINI_A', 'MINI_B', 'GUN_ITEM'):
    start = src.find('static const char *const %s[] = {' % name)
    assert start >= 0, name
    end = src.find('};', start) + 2
    # blank the table but leave a note (keeps line numbers of the rest stable-ish)
    src = src[:start] + ('/* %s now lives in the character file (cycle_char.h). */' % name) + src[end:]

# --- 17. Rig2 path: clear the part mask every frame (2026-12-07) ---
# The SDF path resets s_mask inside draw_avatar, but the Rig2 path never
# did: the mask accumulated every figure position from every past frame,
# so when a scene set s_fig_mode=2 the show-through check in spx()
# skipped the whole band the figure had ever stood in, blacking out the
# scene behind the grown-back figure (Mario + Slug) and clipping MISSION
# COMPLETE. Applied directly (this script is a one-shot record: the
# earlier hooks are already in the file, so re-running aborts at hook 1).
rep('''    /* ---- figure ---- */
    float eye_y;   /* set by both figure paths below; the MJ shades need it */
    if (s_fig_rig2) {''',
'''    /* ---- figure ---- */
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
    if (s_fig_rig2) {''')

open(PATH, 'w').write(src)
print('all template hooks applied OK')
