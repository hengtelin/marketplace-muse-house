# Rig framework v2 beta — held props + squash (2026-12-15)

## Versioning rule

- **v1 is the stable default.** Default firmware builds render exactly
  as before: the 14 s demo is hash-identical (350/350 frames, all four
  Rig2 characters) to the pre-v2 engine and to the stored gate hashes.
- **v2 is beta and opt-in at two levels:**
  1. Build: `CONFIG_MUSE_RIG_V2_BETA=y` (Kconfig, default `n`) defines
     `MUSE_RIG_V2_BETA=1` for the component. Host builds pass
     `-DMUSE_RIG_V2_BETA=1`. Without it the new code is compiled out
     and the new pose fields are ignored.
  2. Pose: `pose2_t` gained appended fields (positional v1
     initializers stay valid, zero-filled). A zero pose is a v1 pose;
     a scene/character opts in by filling `squash` / `propL` / `propR`.
     The idle cycle never does, so the cycle is v1 even in a beta build.

## API

```c
typedef struct {                 /* prop sprite, '.' = empty */
    const char *const *rows; int w, h;
    float ax, ay;                /* attach point, template coords */
    uint8_t (*ch)(char c);       /* char -> palette index */
} rig_prop_sprite_t;

typedef struct {                 /* one hand, one pose */
    const rig_prop_sprite_t *spr;   /* NULL = empty hand */
    float angle, scale, dx, dy;     /* rotate about attach point;
                                       scale 0 = 1; dx/dy rig px */
    int z;  /* <0 behind figure, 0 over body under face, >0 front */
} rig_held_prop_t;

/* pose2_t additions */
float squash;                    /* -0.15..0.15, clamped in engine */
rig_held_prop_t propL, propR;
```

- Squash is a root scale about the ground pivot (feet stay planted,
  feet bones use the unsquashed root), scale-x volume-compensates
  (`sx = 1 - 0.6*squash`). Negative = squash down, positive = stretch.
- Held props anchor at the paw (`rig2_marks` nub positions through the
  bone chain, so squash/tip carry them), rotate about the attach
  point, and draw with mask `M_PROP` (new value 6) so the 2:1
  composite keeps them. `M_PROP` never appears in a rest capture.
- Census: `M_PROP` is passable in the figure-solidity flood — a stick
  sealing a pocket against the body is negative space, not a hole.
  No `M_PROP` pixels exist in v1, so v1 census numbers are unchanged.
- `pose2_at` interpolates `squash`; props switch at the keyframe
  midpoint, never blend.

## Verified envelope (2026-12-15, host)

- Census interior = 0 for Mapupu / girl / Ana / Sketchy across
  squash -0.15..+0.15 with arm extremes and both hands holding props.
- SD-style captures are per-character: Totoro is clean to +0.05
  stretch (prop pockets above that), Pikachu (abandoned) opens holes
  under stretch. **Gate any new character/scene with a squash sweep
  before enabling v2 for it** (`rig-v2-beta/check_v2.c` pattern).
- Taiko rebuilt on the API (sticks in both hands, hit squash):
  census 0/200 frames. Bangboo-style moves (sway rock, hop spin,
  wave + butt wiggle with mic, fall/recover): census 0/200.

## Body underlay / double draw (2026-12-15, later)

A moving arm leaves a notch in the body: the rest capture has no torso
texture behind the arm, so lifting it exposes background at the body's
side. The notch is open to the border, so the census interior metric
never counted it. Fix (beta-only, no API change): double draw. Before
the normal splat, the engine splats an underlay, transformed by the
chest bone so it stays with the body. The underlay is the smooth torso
contour, not the whole arm footprint (the recolored nub protruded as a
bulge on the torso side): per arm-band row, the body silhouette edge
is interpolated between the nearest arm-free body rows above and below
the band, and only arm pixels inside that interpolated edge are filled
(dominant torso colour near the edge -- mode over a small
inward window, rim/accent speckles excluded; outline on the
outermost filled pixel). The indent the arm sat in is filled; the nub
past the contour is not drawn. Rows with no arm-free anchor on one
side (the girl: dress starts at the arm band) fall back to the row's
own body edge. The normal splat then draws body + arms (+ held props)
on top. Filled pixels are a subset of the arm footprint, so at rest
the arm covers the underlay exactly (arm bone == chest
bone at angle 0), so the neutral pose is pixel-identical; in v1 the
whole path is compiled out and renders stay byte-identical (verified:
6-character pose sweep hash unchanged with the beta flag off).

Verified: census interior = 0 across all 12 dance previews for both
Mapupu and the girl with the smooth underlay; Mapupu's torso-side
silhouette in the arm band goes from a 94/163 px bulge to a smooth
96/160 px contour (Uma frame 12, body-mask edges); v1 renders
byte-identical before/after (2400-frame dance hash unchanged, beta
flag off). Feet need no underlay: shoe lift keeps the leg (body mask)
in place and the shoe stays attached to it.

## .mchar compatibility

No format change. `.mchar` version stays 1 (`MCHAR_VERSION`, header
u16; parser rejects anything else). Props/squash are pose-side, not
character data: every existing SD character loads and renders as v1,
and in a beta build it simply never receives v2 pose fields from the
cycle. If a future format wants per-character prop sprites, add a new
TLV type (unknown TLVs are skippable by design) rather than bumping
the version; only a breaking layout change earns version 2, and old
firmware would reject it cleanly with `MCHAR_ERR_VERSION`.

## Migration

- Nothing to migrate for v1: no code, character, or SD card changes.
- To use v2 in a scene: enable the Kconfig flag for that build, fill
  the pose fields in the scene's pose synthesis, run the squash/prop
  census sweep for every character the scene can show, board-check.
- Promotion to stable (dropping the beta gate) needs: board pass on a
  beta build, per-character sweeps for SD characters in the group,
  and a decision that the cycle itself may use squash/props.

## Known gaps (not in v2 beta)

- No particle layer (dizzy stars, hit sparks are compositor overlays).
- No true spin/turn (scale-x fake or back capture still future work).
- Arms remain single-bone nubs; held props carry the read.
- No dance-program table; choreography is still hand-authored poses.

## Beta firmware integration (2026-12-15)

ES3C28P build enables `CONFIG_MUSE_RIG_V2_BETA=y` (device sdkconfig).
With the flag on: hires figure layer (scene 128x80 / figure 256x160
direct / foreground 128x80+alpha, composited in `cycle_pixel_scale`),
interleaved small moves (Uma/Paw/Cheer/Bangboo, 8 insertions, only at
centre-stand boundaries after a complete action; 286.4s Rig2/SD
timeline), and SDF original Mapupu at 2x (analytic avatar +
2x badge/sprout/face stamps, talk face preserved, no small moves,
238.4s timeline). Flag off: v1 grid path and timeline unchanged.
Board bench (face-frame ms) still owed before promotion.

## 2026-12-19 engine fixes (shipped v1.6.1)

Blink/grin/happy measured-geometry overlays, tall-capture excursion
cap + ≤8px figure shift, gapfill cap 72 + M_PROP-consistent flood:
see character-engine.md. Note the audit headline stands: this flag
is already ON in the shipped ES3C28P build (v1.6.0); board bench /
pass and per-SD sweep remain owed, and turning it off now would be
a visible regression, not a rollback.
