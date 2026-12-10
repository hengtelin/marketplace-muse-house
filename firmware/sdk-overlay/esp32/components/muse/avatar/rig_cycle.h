/* rig_cycle.h — Rig2 figure path for the firmware-cycle template.
 *
 * The template's figure can be rendered two ways (see README.md):
 *   SDF  — the procedural avatar in muse_pixel_template.c (default).
 *   Rig2 — rig-generic's capture-warp engine (rig_cycle_engine.c, a copy
 *          of rig-generic/rig_engine.c with a figure-only entry point).
 *
 * This header is the only thing the template TU includes from the Rig2
 * side. It deliberately does NOT include rig.h or muse_pixel.h: the rig
 * engine works on a 256x160 stage (MUSE_PX_W=256) while the template
 * works on 128x80, and the two muse_pixel.h headers must never meet in
 * one translation unit. All Rig2 state is reached through rig_cycle.c,
 * the one TU that includes rig.h.
 *
 * Coordinate convention: the rig engine renders its figure into a
 * 256x160 index framebuffer. The template composites it 2:1 into its
 * 128x80 grid:
 *     tx = cx + (rx - 128) / 2,   ty = feet_y + (ry - 152) / 2
 * where (cx, feet_y) is the figure's ground-pivot position in template
 * coords. Palette indices are the same 32 roles in both worlds, but the
 * RGB behind a role can differ (the girl's hair lives in rig C_G0, the
 * template's C_G0 is the live mode glow), so the composite remaps
 * indices by RGB equality against the cycle character's palette.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/* One warped-figure pose. Same fields as rig-generic's pose2_t (see
 * rig_engine.c): tip rotates the pelvis chain about the ground pivot,
 * dy shifts the whole figure down (rig px), waist/chest/head are spine
 * joints (radians), armL/armR rotate the arms about the shoulders
 * (0 = hanging, +left/-right = up overhead, same sign convention as
 * the template's SDF limb angles), sink drops the pelvis (hip hinge),
 * face 1 = happy eyes + grin, footL/footR lift each foot off the floor
 * (rig px, 0 = planted, capped at 5 in the engine). The head cap
 * (|head| <= 0.10, 0.18 only inside a full bend) is enforced inside
 * the engine. */
typedef struct {
    float tip, dy, waist, chest, head, armL, armR, sink;
    int face;   /* 0 normal, 1 happy */
    float footL, footR;   /* foot lift off the floor, rig px (0 = planted) */
} pose2_t;

/* One demo-timeline keyframe (the engine's KEYS2 table). */
typedef struct { float t; pose2_t p; } key2_t;

/* Pose-dependent landmarks, rig coords (256x160 stage), after bone_mats. */
typedef struct {
    float neck_x, neck_y, chest_x, chest_y, pelvis_x, pelvis_y;
    float ground_x, ground_y;
    float eye_lx, eye_ly, eye_rx, eye_ry;
    float paw_lx, paw_ly, paw_rx, paw_ry;
} rig2_marks_t;

/* Pose-independent face geometry, measured off the rest capture. */
typedef struct {
    float face_top;   /* topmost M_FACE row, rig coords */
    float face_hw;    /* half-width of the M_FACE bbox, rig px */
    float mouth_x, mouth_y;   /* C_MOUTH centroid, rig coords */
    float rest_top;   /* topmost figure row, rig coords */
} rig2_face_t;

/* Cycle drivers for one frame, as computed by muse_pixel_template.c.
 * rig2_cycle_pose() turns these into a pose2_t; see rig_cycle.c for
 * the beat table. */
typedef struct {
    float pos_x, bob, hop, lean, gait, t;
    float armL, armR;   /* SDF limb angles from the arm-pose switch */
    float happy;
    int standing, dance, dmj, dgang, dkpop, dhop, dtwirl;
    int walking, walkwrap, pmove, smove;
    int singL, singR;
    float gtL, gtR, pt;
    int jumping, jumpwrap;
} rig2_drivers_t;

/* Costume anchors in template coords (128x80 grid). */
typedef struct {
    float eye_x, eye_y;   /* eye line (transformed eye midpoint) */
    float hat_y;          /* hat seat: eye line - 14 */
    float chest_y;        /* transformed chest pivot */
    float belly_y;        /* transformed pelvis pivot (badge) */
    float body_hw;        /* rest_w / 4 */
    float face_hw;        /* M_FACE half-width, template px */
} rig2_anchor_t;

/* --- engine copy (rig_cycle_engine.c) --- */
/* Render the figure only (no floor, shadow, prop or sparkles) for an
 * explicit pose into the engine's 256x160 index framebuffer. t drives
 * the blink cycle; happy 1 draws the happy face. */
void rig2_render_pose(const pose2_t *p, float t, int happy);
/* Read-only access to that framebuffer and its part mask. */
const uint8_t *rig2_fb(void);
const uint8_t *rig2_mask(void);
/* Landmarks for a pose, and the character's face geometry. */
void rig2_marks(const pose2_t *p, rig2_marks_t *m);
void rig2_face_geom(rig2_face_t *g);

/* --- template-side wrapper (rig_cycle.c) --- */
/* Select the rig character by name and build the palette remap from the
 * cycle character's FIXED palette. (Takes name + palette, not the
 * cycle_char_t, because rig.h and cycle_char.h both define the C_*
 * enum and must never meet in one translation unit.) */
void rig2_select_character(const char *name, const uint32_t *palette);
/* Data-based selection for SD-loaded characters: rig_char is a
 * const rig_char_t* (opaque here, rig.h must not meet cycle_char.h),
 * palette is the character's cycle palette for the RGB remap. The
 * struct must stay stable and unmutated for the boot (pointer-identity
 * caches in the engine). */
void rig2_select_character_data(const void *rig_char, const uint32_t *palette);
void rig2_cycle_pose(const rig2_drivers_t *d, pose2_t *out);
void rig2_last_pose(pose2_t *out);
/* Composite the last rig2_render_pose() framebuffer 2:1 into the
 * template's fb/mask at (cx, feet_y). scene_flat remaps the dress tones
 * (C_BD->C_MOUTH, C_BL/C_BH->C_BM) so a flat character keeps her dress
 * colour inside scenes, mirroring the SDF scene_flat rule. */
void rig2_composite(uint8_t *tfb, uint8_t *tmask, float cx, float feet_y, int scene_flat);
void rig2_anchors(const pose2_t *p, float cx, float feet_y, rig2_anchor_t *a);
