/* rig_cycle.c — template-side Rig2 wrapper.
 *
 * Owns: character selection (cycle character -> rig character),
 * the palette-index remap (rig indices -> template indices, by RGB),
 * the cycle beat table (cycle drivers -> pose2_t), the 2:1 composite
 * of the rig framebuffer into the template grid, and the costume
 * anchors. Only this TU includes rig.h (256x160 stage); the template
 * TU talks to it through rig_cycle.h.
 */
#include "rig_cycle.h"
#include "rig.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"

static const char *TAG = "rig2";

static const rig_char_t *RIG;
static uint8_t s_remap[C_COUNT];
static pose2_t s_last_pose;
static bool s_have_last;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Palette remap: for each rig index, the template index whose FIXED
 * palette RGB is identical. Falls back to the same role index (the
 * roles are the same 32 in both worlds; only a few RGBs differ).
 * Cases that matter, verified by the build log printout:
 *   - girl hair: rig C_G0 (0x141218) -> template C_SHADOW (0x141218).
 *     Without this the bob would render in the live mode-glow colour,
 *     because the template overwrites C_G0..C_G3 every frame.
 *   - Mapupu's stray C_ACC/C_SPK capture pixels (a few sparkle specks
 *     from the reference render) have no RGB match and fall back to
 *     the same role, so they render in the template's live accent /
 *     sparkle colours, exactly like the SDF figure's sparkles.
 *   - C_RIM falls back to itself: the template recomputes it per frame
 *     as mix(C_BL, accent), which is also what the SDF figure uses.
 */
void rig2_select_character_data(const void *rig_char, const uint32_t *palette)
{
    RIG = (const rig_char_t *)rig_char;
    rig_set_character(RIG);
    for (int c = 0; c < C_COUNT; c++) {
        uint8_t m = (uint8_t)c;
        for (int d = 0; d < C_COUNT; d++) {
            if (palette[d] == RIG->palette[c]) { m = (uint8_t)d; break; }
        }
        s_remap[c] = m;
    }
    ESP_LOGI(TAG, "character %s (rig %s)", RIG->name, RIG->name);
    for (int c = 0; c < C_COUNT; c++)
        if (s_remap[c] != c) ESP_LOGI(TAG, "remap %d->%d", c, s_remap[c]);
    s_have_last = false;
}

void rig2_select_character(const char *name, const uint32_t *palette)
{
    const rig_char_t *rig = !strcmp(name, "sketchy") ? &CHAR_SKETCHY :
                            !strcmp(name, "ana") ? &CHAR_ANA :
                            !strcmp(name, "girl") ? &CHAR_GIRL : &CHAR_MAPUPU;
    rig2_select_character_data(rig, palette);
}

/* ---------- cycle beat table: drivers -> pose2_t ---------- */
/* The 14 s demo timeline is NOT the cycle: the wide cycle's dances,
 * songs, stands and walks need their own poses. This table maps the
 * template's per-frame drivers (same values the SDF arm-pose switch
 * uses) to rig poses. Rules:
 *   - no full bend: the spine takes a little (waist/chest sway) and
 *     the body tips instead (tip = lean in px -> radians). The Slug
 *     pick-up tip is NOT a pose: the existing s_tip_ang roll pass
 *     tips the composited figure rigidly, exactly as it tips the SDF
 *     figure.
 *   - hands cannot touch each other: arm angles come straight from
 *     the SDF switch (which was built that way) and are clamped to
 *     the v5 sweep's verified envelope (+-2.6). Hand-to-hand transfer
 *     stays a toss, and the wide cycle holds no prop anyway.
 *   - head cap: |head| <= 0.10 from neutral (the engine enforces it
 *     again in bone_mats); this table never asks for more.
 *   - hop/bob are NOT in the pose: they move the whole figure at
 *     composite time (rig_y0), so the feet stay planted in the warp
 *     and the figure leaves the ground cleanly, like the SDF hop.
 *   - sink stays 0 in the wide cycle: nothing here bends to the floor.
 */
void rig2_cycle_pose(const rig2_drivers_t *d, pose2_t *out)
{
    pose2_t p;
    memset(&p, 0, sizeof(p));
    p.tip = d->lean * 0.02f;   /* lean px -> rad: +-1.5 px -> +-0.03 rad */
    p.dy = 0.0f;
    p.sink = 0.0f;
    float waist = 0.0f, chest = 0.0f, head = 0.0f;

    if (d->dmj) {
        if (d->pt < 3.5f) {            /* moonwalk glide: lean back a touch */
            waist = -0.06f; chest = -0.04f;
        } else if (d->pt < 4.5f) {    /* spin: upright, the roll pass turns her */
            waist = 0.0f; chest = 0.0f;
        } else if (d->pt < 6.0f) {    /* toe-stand: tall, chest up */
            waist = 0.04f; chest = 0.06f;
        } else {                      /* kick steps: alternating sway */
            waist = sinf(d->pt * 7.0f) * 0.08f;
            chest = sinf(d->pt * 7.0f) * 0.05f;
        }
    } else if (d->dgang) {
        waist = fabsf(sinf(d->pt * 8.0f)) * 0.10f;   /* horse-ride bounce */
        chest = sinf(d->pt * 8.0f) * 0.05f;
        if (d->pt >= 4.0f && d->pt < 6.0f) { waist = 0.06f; chest = 0.02f; }   /* lasso: steady */
    } else if (d->dkpop) {
        waist = sinf(d->pt * 3.0f) * 0.08f;
        chest = sinf(d->pt * 3.0f) * 0.05f;
        if (d->pt >= 3.0f && d->pt < 5.0f) { waist = 0.05f; chest = 0.08f; }   /* heart hands: chest out */
    } else if (d->dhop) {
        waist = fabsf(sinf(d->pt * 9.0f)) * 0.06f;   /* hop bounce in the spine */
    } else if (d->dtwirl) {
        waist = sinf(d->pt * 2.0f) * 0.06f;
    } else if (d->walking || d->walkwrap || d->pmove || d->smove) {
        waist = sinf(d->gait) * 0.06f;               /* step sway */
        chest = sinf(d->gait) * 0.03f;
    } else if (d->singL && d->gtL >= 2.0f && d->gtL < 22.0f) {
        waist = sinf(d->gtL * 1.8f) * 0.06f;         /* country two-step sway */
        chest = sinf(d->gtL * 3.5f) * 0.04f;
    } else if (d->singR && d->gtR >= 2.0f && d->gtR < 22.0f) {
        waist = sinf(d->gtR * 1.8f) * 0.08f;         /* rock sway */
        chest = fabsf(sinf(d->gtR * 6.3f)) * 0.06f;  /* rock bounce */
    } else if (d->standing) {
        waist = sinf(d->t * 1.8f) * 0.03f;           /* idle breathe sway */
    }
    /* Head counter-tilts against the waist, capped at 0.10. */
    head = clampf(-waist * 0.5f, -0.10f, 0.10f);

    p.waist = waist;
    p.chest = chest;
    p.head = head;
    /* Arms come straight from the SDF arm-pose switch (same angles,
     * same sign convention: 0 = hanging, +left/-right = up overhead),
     * clamped to the v5 sweep's verified envelope. */
    p.armL = clampf(d->armL, -2.6f, 2.6f);
    p.armR = clampf(d->armR, -2.6f, 2.6f);
    /* Feet (the owner 2026-12-07): step / tap in time with the beat — the
     * warp used to keep both feet glued to the floor. Alternating
     * lifts, phase-locked to the gait / song / dance clock; planted
     * while standing. Lift is rig px, capped at 5 in the engine. */
    float fl = 0.0f, fr = 0.0f;
    if (d->walking || d->walkwrap || d->pmove || d->smove) {
        fl = fmaxf(0.0f, sinf(d->gait)) * 4.5f;
        fr = fmaxf(0.0f, -sinf(d->gait)) * 4.5f;
    } else if (d->dmj) {
        fl = fmaxf(0.0f, sinf(d->pt * 7.0f)) * (d->pt < 6.0f ? 2.5f : 4.0f);
        fr = fmaxf(0.0f, -sinf(d->pt * 7.0f)) * (d->pt < 6.0f ? 2.5f : 4.0f);
    } else if (d->dgang) {
        fl = fmaxf(0.0f, sinf(d->pt * 8.0f)) * 4.0f;
        fr = fmaxf(0.0f, -sinf(d->pt * 8.0f)) * 4.0f;
    } else if (d->dkpop) {
        fl = fmaxf(0.0f, sinf(d->pt * 6.0f)) * 3.5f;
        fr = fmaxf(0.0f, -sinf(d->pt * 6.0f)) * 3.5f;
    } else if (d->dhop) {
        fl = fmaxf(0.0f, sinf(d->pt * 9.0f)) * 3.0f;
        fr = fmaxf(0.0f, -sinf(d->pt * 9.0f)) * 3.0f;
    } else if (d->dtwirl) {
        fl = fmaxf(0.0f, sinf(d->pt * 4.0f)) * 2.0f;
        fr = fmaxf(0.0f, -sinf(d->pt * 4.0f)) * 2.0f;
    } else if (d->singL && d->gtL >= 2.0f && d->gtL < 22.0f) {
        fl = fmaxf(0.0f, sinf(d->gtL * 5.6f)) * 4.0f;
        fr = fmaxf(0.0f, -sinf(d->gtL * 5.6f)) * 4.0f;
    } else if (d->singR && d->gtR >= 2.0f && d->gtR < 22.0f) {
        fl = fmaxf(0.0f, sinf(d->gtR * 6.3f)) * 4.5f;
        fr = fmaxf(0.0f, -sinf(d->gtR * 6.3f)) * 4.5f;
    }
    p.footL = fl;
    p.footR = fr;
    /* Happy face (happy eyes + grin) while dancing, jumping, or petted
     * -- the same condition the SDF path uses for EYES_HAPPY/GRIN. */
    p.face = (d->happy > 0.2f || d->jumping || d->jumpwrap || d->dance) ? 1 : 0;

    *out = p;
    s_last_pose = p;
    s_have_last = true;
}

void rig2_last_pose(pose2_t *out)
{
    if (s_have_last) *out = s_last_pose;
    else memset(out, 0, sizeof(*out));
}

/* ---------- 2:1 composite ---------- */
void rig2_composite(uint8_t *tfb, uint8_t *tmask, float cx, float feet_y, int scene_flat)
{
    const uint8_t *rfb = rig2_fb();
    const uint8_t *rmask = rig2_mask();
    /* Rig stage is 256x160, template grid 128x80: each template pixel
     * samples the 2x2 rig block under it (majority vote, ties -> first)
     * so the downsample is stable and unbiased. */
    for (int ty = 0; ty < 80; ty++) {
        int ry0 = (int)floorf(2.0f * (ty - feet_y) + 152.0f);
        for (int tx = 0; tx < 128; tx++) {
            int rx0 = (int)floorf(2.0f * (tx - cx) + 128.0f);
            int best = -1, bestn = 0;
            uint8_t bestm = 0;
            for (int dy = 0; dy < 2; dy++) {
                for (int dx = 0; dx < 2; dx++) {
                    int rx = rx0 + dx, ry = ry0 + dy;
                    if (rx < 0 || rx >= 256 || ry < 0 || ry >= 160) continue;
                    int j = ry * 256 + rx;
                    uint8_t m = rmask[j];
                    if (m == 0) continue;   /* M_NONE */
                    int cnt = 1;
                    uint8_t c = rfb[j];
                    /* count this index among the (up to) 4 samples */
                    for (int ey = 0; ey < 2; ey++)
                        for (int ex = 0; ex < 2; ex++) {
                            if (ex == dx && ey == dy) continue;
                            int erx = rx0 + ex, ery = ry0 + ey;
                            if (erx < 0 || erx >= 256 || ery < 0 || ery >= 160) continue;
                            int ej = ery * 256 + erx;
                            if (rmask[ej] != 0 && rfb[ej] == c) cnt++;
                        }
                    if (cnt > bestn) { bestn = cnt; best = c; bestm = m; }
                }
            }
            if (best < 0) continue;
            /* Scene-flat dress tones (girl): the template's scene
             * palette overrides C_BD/C_BL/C_BH to Mapupu blue, so a
             * flat character's dress would go blue in scenes -- remap
             * the dress tones first, mirroring the SDF scene_flat rule
             * (2-tone: mid + dark maroon). */
            int c = best;
            if (scene_flat) {
                if (c == 3) c = 17;        /* C_BD -> C_MOUTH */
                else if (c == 5 || c == 6) c = 4;   /* C_BL/C_BH -> C_BM */
            }
            int ti = ty * 128 + tx;
            tfb[ti] = s_remap[c];
            tmask[ti] = bestm;
        }
    }
    /* The 2:1 vote can seal a 1 px seam into an enclosed hole that the
     * engine's own gap fill never saw (it works at 256x160). Run the
     * engine's stage-1 rule at template scale: a mask-empty cell with
     * >= 5 figure neighbours takes the majority colour. This only ever
     * touches interior pinholes, never open background. */
    for (int pass = 0; pass < 2; pass++) {
        for (int y = 1; y < 79; y++) {
            for (int x = 1; x < 127; x++) {
                int j = y * 128 + x;
                if (tmask[j] != 0) continue;
                int cnt[32] = { 0 };
                int tot = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        int nj = (y + dy) * 128 + (x + dx);
                        if (tmask[nj] != 0) { cnt[tfb[nj]]++; tot++; }
                    }
                if (tot >= 5) {
                    int best = 0;
                    for (int c = 1; c < 32; c++) if (cnt[c] > cnt[best]) best = c;
                    tfb[j] = (uint8_t)best;
                    tmask[j] = 1;   /* M_BODY */
                }
            }
        }
    }
}

/* ---------- costume anchors ---------- */
void rig2_anchors(const pose2_t *p, float cx, float feet_y, rig2_anchor_t *a)
{
    rig2_marks_t m;
    rig2_marks(p, &m);
    rig2_face_t g;
    rig2_face_geom(&g);
    /* Eye line: transformed eye midpoint, mapped 2:1. */
    float ex = (m.eye_lx + m.eye_rx) * 0.5f;
    float ey = (m.eye_ly + m.eye_ry) * 0.5f;
    a->eye_x = cx + (ex - 128.0f) * 0.5f;
    a->eye_y = feet_y + (ey - 152.0f) * 0.5f;
    a->hat_y = a->eye_y - 14.0f;   /* hat seat, same offset as the SDF path */
    a->chest_y = feet_y + (m.chest_y - 152.0f) * 0.5f;
    a->belly_y = feet_y + (m.pelvis_y - 152.0f) * 0.5f;
    a->body_hw = (float)rig_character()->rest_w * 0.25f;
    a->face_hw = g.face_hw * 0.5f;
}
