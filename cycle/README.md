# Firmware idle cycle — character template

The 238.4 s idle loop from the Oct 18 firmware, as a template: the
timeline, choreography, stands, songs, signs and both scenes are
character-agnostic. A character is just data. Mapupu is one character;
the Rig2 girl is the first new one on it.

## What is template vs character

**Template** (`muse_pixel_template.c`, derived from
the original merged renderer (not in repo) — see
`apply_template.py`, which reproduces every hook from the original
file with assertions):

- master cycle 238.4 s: wide 192 s cycle (stand A, MJ, portal walk,
  SIGN "MARKETPLACE", dance hop, COUNTRY SONG, stand B, portal jump,
  PARK "CONNECT USERS", Gangnam, walk round, SIGN "DRIVE IMPACT",
  twirl, jump, PARK "MOVE FAST", ROCK SONG, K-pop) with the MARIO
  scene (21.8 s, master 83–104.8) and the Metal Slug scene (24.6 s,
  master 163.8–188.4) inserted; the wide clock parks at 2 s during
  scenes. All `pos_x` / gait / bob / lean / hop drivers, the arm-pose
  switch, dances, songs, signs, parks, portals, and both scene scripts
  never mention a character.
- the SDF avatar (`draw_avatar`): superellipse body, fur shading,
  face panel, eyes/mouth/blush, limbs — driven by `avatar_t` joints.
  This is one of two figure renderers; the other is Rig2 (below).
  Both draw into the same `s_fb` / `s_mask`, so the stands, songs,
  signs, scenes, spins and dissolves are renderer-agnostic.
- scene worlds (Mario level, Slug battlefield, tank, enemies, POW)
  and all song/sign/park text.

**Character** (`cycle_char.h`, one file per character):

- `palette[32]` — same role indices as the merged renderer and
  rig-generic's `rig.h`. Rules for a new palette:
  - `C_BD/C_BM/C_BL/C_BH` are the figure's suit/dress tones in the
    wide cycle. In scenes `C_BD/C_BL/C_BH` are overridden back to
    Mapupu blue (tank hull, Mario sky); `C_BM` stays the character's
    (the mini sprite's body is `'B'` = `C_BM`).
  - Keep `C_LEAF` green, `C_SKIN` cream, `C_NOSE` red, `C_OUT` dark
    navy, `C_WHITE` white: scene art shares those indices (Mario
    pipes, Slug soldiers/grass, mushroom, bandana).
  - Hair is `C_SHADOW` (near-black) for a bob. `C_G0..C_G3` are the
    mode glow ramp, overwritten every frame — never use them for a
    fixed character colour.
- `head`: `HEAD_EARS` (Mapupu) or `HEAD_BOB` (girl). The bob is one
  wide shallow cap behind the head + bangs across the top of the face
  panel + side locks framing the face — all masked `M_EAR`, so spins,
  dissolves and the cowboy-hat skip treat hair exactly like ears.
  (Two side ellipses read as horns — caught on the first girl render.)
- flags: `badge` (Marketplace shop on the belly), `sprout`,
  `nose`, `afro` (rock song — dropped for the girl, it conflicts
  with a bob), `hat_skip_ear` (cowboy hat skips `M_EAR` pixels).
- `scene_flat`: in scenes the figure's fur uses only `C_BM` (mid) and
  `C_MOUTH` (dark maroon, unused by scene art) — 2 tones, no
  `C_BL/C_BH/C_RIM`. This is what lets the scene override keep the
  Mario sky and the tank blue without recolouring the dress. Mapupu
  is `false` (her blues ARE the scene blues). Without it the girl's
  dress went blue in scenes (v2) or the Mario sky went pink (v3) or
  the dress's shadow side went blue (v4) — all caught in renders.
- `mini_a` / `mini_b`: the 12×14 scene sprites in `spr_ch()` alphabet
  (`'B'` body, `'D'` outline/hair, `'K'` skin, `'E'` eye, `'N'` nose,
  `'W'` white, `'F'` feet, `'G'` leaf, `'O'` heart, `'T'` skin shade,
  `'Y'` tongue, `'H'` highlight). Two walk frames, feet row only.
- `floor_item` (+ `floor_item_is_flower`): the item picked up in the
  Slug scene — Mapupu's gun, the girl's flower (red petals, yellow
  centre, green stem; `fire_fx` draws it at the hand instead of the
  gun). The Mario mushroom, bandana, cowboy hat, fedora and
  sunglasses are scene/song costumes and stay for every character.

## The Rig2 figure renderer (2026-12-07)

The characters can also be rendered with their real Rig2 pixels
instead of the procedural SDF avatar. `rig_cycle.c` + the generated
`rig_cycle_engine.c` (a copy of `engine/rig_engine.c`, made by
`make_rig_cycle_engine.py` — do not hand-edit the copy) drive the
rig warp from the cycle timeline, and composite the 256×160 rig
framebuffer 2:1 into the template's 128×80 grid. Backgrounds,
stands, songs, signs and both scene worlds are untouched.

- **Pose synthesis** (`rig2_cycle_pose`): the 14 s demo timeline is
  NOT the cycle — every wide-cycle beat (stands, MJ, Gangnam,
  K-pop, twirl, hop, portal walk/jump, country, rock, lean-to-pick-up)
  is mapped to a `pose2_t` keyframe sequence. `tip = lean * 0.02`,
  `dy = 0`, `sink = 0` (bob/hop move the whole figure at composite
  time; nothing bends to the floor). Head counter-tilts against the
  waist, capped at |head| ≤ 0.10. Arms come straight from the SDF
  arm-pose switch (same angles, same sign convention), clamped to
  the v5 sweep envelope ±2.6. No full bend — rotate/tip instead;
  hands never touch; hand-to-hand transfer is by toss. The Slug
  pick-up tip is NOT a pose bend: the existing `s_tip_ang` roll pass
  tips the composited figure rigidly, exactly as it tips the SDF one.
- **Composite**: rig 256×160 → template 128×80 is exactly 2:1
  (majority vote over each 2×2 rig block), anchored so the figure's
  feet land on the template floor. Palette remap by RGB equality
  (rig indices → template indices; the girl's hair lives in rig
  `C_G0` = template `C_SHADOW`). In scenes, scene-flat characters
  (girl) remap `C_BD→C_MOUTH`, `C_BL/C_BH→C_BM`, mirroring the SDF
  `scene_flat` rule. A template-scale gap fill (the engine's stage-1
  3×3 rule, 2 passes) closes 1 px seams the 2:1 vote can seal.
- **Costumes** (fedora, cowboy hat, afro, sunglasses, mic, guitar,
  sign, park) are anchored from the rig landmarks (`rig2_anchors`):
  hat seat = transformed eye line − 14, `j.cy` = transformed chest
  pivot, badge stamped at the transformed pelvis pivot. The sprout
  and face are baked into the rest capture; blink/happy overlays
  happen inside the warp.
- **Mario / Slug minis: kept the template's hand-drawn 12×14 sprites.**
  A Rig2 figure scaled to 12×14 would be an unreadable blob; the
  minis are already per-character data (`mini_a`/`mini_b`). The wide
  figure dissolves inside scenes via the existing
  `erase_figure`/`s_fig_mode` and shows through during grow-backs.
- **Runtime switch**: `cycle_set_figure_renderer(1)` in
  `muse_pixel_template.c` (SDF is the default 0). One unified binary
  `anim_template` serves both renderers:
  `./anim_template <mapupu|girl|ana> <frames_dir> <sdf|rig2>`.
  The SDF path is unchanged and still the regression gate.
- **Deliverables**: `girl_firmware_idle_full_238s_rig2_v1.mp4`
  (3.1 MB) and `mapupu_firmware_idle_full_238s_rig2_v1.mp4`
  (3.3 MB), both 238.4 s, 512×320. These will NOT match the SDF
  videos — different figure renderer. The correct comparison is the
  rig-generic rest captures and demo GIFs, not the SDF renders
  (see gates below).

## How to add a new character

1. Copy `char_girl_cycle.c` to `char_<name>_cycle.c`.
2. Fill in the palette (follow the rules above), the head style and
   flags, the two 12×14 mini frames, and the 9×4 floor item.
3. Add the `extern` to `cycle_char.h` and the file to the build in
   `render_cycle.py` (and `anim_template.c`'s selection).
4. Render and check the frames in `verify/` (see below). No driver
   changes.

**For the Rig2 path**, a character also needs a Rig2 capture:
a `engine/char_<name>.c` (palette, accent, rest texture,
floor_y, pivots, nub/eye positions, skin bands, prop rows) built
the same way as `char_mapupu.c` / `char_girl.c` — the Rig2 path
takes the character from that data, with no per-character code in
the engine. The template-side `char_<name>_cycle.c` is still needed
for the palette, minis and floor item, and the costumes are anchored
from the rig landmarks automatically. Then run gates (a)–(c) below
before shipping a full cycle.

## Build / render

```
python3 render_cycle.py <mapupu|girl|ana> [out.mp4]
```

Builds `anim_template` (host harness, 40 ms/frame, 512×320 — same as
`mapupu-merged/anim_merged.c`), renders the full 238.4 s cycle
(5,960 frames), encodes H.264 MP4 at 25 fps, deletes the ~2.8 GB of
intermediate PPMs. The harness also samples a figure-solidity census
every 0.4 s (same interior-hole metric as rig-generic's `rig_census`;
see `cycle_census()` in the template).

For the Rig2 path, render the frames directly (the script defaults
to the SDF path):

```
./anim_template girl frames_girl_rig2 rig2
./anim_template mapupu frames_mapupu_rig2 rig2
ffmpeg -framerate 25 -i frames_girl_rig2/idle/%03d.ppm -c:v libx264 \
  -pix_fmt yuv420p -crf 22 -movflags +faststart \
  girl_firmware_idle_full_238s_rig2_v1.mp4
```

Render on real disk, never `/tmp` (512 MB tmpfs — 5,960 PPMs need
~2.8 GB and writes fail silently past ~frame 1073).

## Verification (2026-12-06)

- **Mapupu regression gate — PASSED.** The template with Mapupu
  renders **byte-identical (md5) to the original merged renderer on
  all 5,960 frames** (rebuilt `anim_merged` from `mapupu-merged/`
  and compared every frame). The template's Mapupu frames are also
  the reference video `mapupu-merged/mapupu_firmware_idle_full_238s.mp4`
  up to H.264 noise.
- **Girl, v5** (`girl_firmware_idle_full_238s_v5.mp4`, 3.6 MB,
  238.4 s, 512×320, 5,960 frames): frames checked by eye at t=5
  (stand), 10 (MJ/fedora), 15, 60 (country, cowboy hat + guitar),
  90 (Mario level, blue sky, girl mini), 100 (Mario grow-back, blue
  sky, red dress), 130 (Gangnam), 165 (Slug opening — red dress,
  flower on the floor), 170 (Slug level, blue sunset bands, tank,
  bunker, POW), 185 (Slug walk-out, "MISSION COMPLETE", blue tank
  wreck), 210/220 (rock, sunglasses + mic, "BUY IT NOW"/"ROCK IT
  OUT"). Census worst over the whole cycle: **1 enclosed px**
  (one 1 px speck at t=19.6) — the same order as Mapupu's
  pre-existing 3 (SDF dither specks, present in the shipped renderer
  too). The wide cycle is pixel-identical between v2 and v5.
- Verification frames are in `verify/` (`girl_v5_t*.png` are the
  shipped version; `girl_v2/v3/v4_t*.png` show the three defects
  found and fixed along the way).

## Verification — Rig2 path (2026-12-07)

- **Gate (a) rest identity — PASSED both.** Each character at
  neutral through the Rig2 path matches its rig-generic rest
  capture with 0 diffs: Mapupu 5,569/5,569 px (0 missing, 0 index
  diffs; 73 extra px are gap-fill additions), girl v12 6,584/6,584
  px (0 missing, 0 diffs; 57 extra). .
- **Gate (b) demo equivalence — PASSED both.** The 14 s demo
  timeline through the new path is hash-identical (FNV-1a over the
  scaled 512×320 RGB565 framebuffer) to the original
  `engine/rig_engine.c` on **350/350 frames**, for Mapupu and
  for the girl. The warp is not regressed. Harness:
  `rig2_gates/gate_b.c`.
- **Gate (c) pose sweep — PASSED both.** 126 cycle poses swept
  (sampled from the rendered pose dumps) plus 6 demo controls:
  **worst interior = 0** for the girl and for Mapupu among the
  cycle poses.   `sweep_census_{girl,mapupu}.csv`.
  - One control is NOT 0: the girl's demo-lean control
    (A03, waist −0.46, sink 10) opens a 48 px hole. That pose is
    the 14 s demo's deep bend, not a cycle pose (the cycle caps
    waist at ±0.10 and never sinks). The hole is pre-existing in
    the original engine — `engine/census_check` reports the
    same 48 px at t=6.8 — and appeared with the v12 capture; it is
    not a regression from this work and does not affect the cycle.
    It is visible in the existing `previews_girl_v12.gif` lean.
    (The rig-generic README's "0 at every sampled t" claim predates
    the v12 capture.)
  - In-video census over the full 238.4 s Rig2 cycle: worst
    **0 enclosed px for both characters** (the composite-scale gap
    fill closed the two 1 px downsample specks the first girl
    render had at t=27.6).
- **Girl Rig2** (`girl_firmware_idle_full_238s_rig2_v1.mp4`,
  3.1 MB, 238.4 s): frames checked by eye at t=10 (MJ — black bob
  with bangs, red dress, white collar, fedora + sunglasses), 60
  (country — cowboy hat, red guitar, "MAKE A DEAL"), 90 (Mario —
  blue sky, ? block, bricks, pipe, girl mini), 170 (Slug — sunset
  bands, blue tank, sandbags, bunker, girl mini), 220 (rock —
  "ROCK IT OUT", sunglasses, mic, grin), 232 (K-pop heart hands —
  paws framing the face). No tearing or holes.
- **Mapupu Rig2** (`mapupu_firmware_idle_full_238s_rig2_v1.mp4`,
  3.3 MB, 238.4 s): frames checked by eye at t=10 (MJ — blue bunny
  hood, sprout, fedora + sunglasses, belly badge), 60 (country —
  cowboy hat around the ears, red guitar, "MAKE A DEAL"), 90
  (Mario — Mapupu mini), 170 (Slug — tank, sandbags, Mapupu mini),
  220 (rock — afro, sunglasses, mic, badge), 232 (K-pop — same
  pose as the SDF frame; her short blue paws sit at her face sides
  and blend into her wide hood, exactly as in the SDF render).
- Verification frames: `verify/rig2/{girl,mapupu}_rig2_t{10,60,90,
  170,220}.png`, plus `girl_rig2_t27.6.png` (specks fixed) and the
  K-pop zooms. Frames extracted from the delivered MP4s
  (`{girl,mapupu}_mp4_t10.png`) match the PPMs.
- **SDF path re-verified with the final binary**: Mapupu SDF still
  **5,960/5,960 frames byte-identical** to `frames_mapupu5/`;
  `girl_firmware_idle_full_238s_v5.mp4` is untouched.

## Verification — Rig2 path v2 (2026-12-07, the owner's four fixes)

Deliverables: `girl_firmware_idle_full_238s_rig2_v2.mp4` (3,123,116 B,
238.4 s) and `mapupu_firmware_idle_full_238s_rig2_v2.mp4` (3,205,461 B,
238.4 s). Girl demo v13: `engine/previews_girl_v13.gif`.

- **Feet that dance (Task 1).** `pose2_t` gained `footL`/`footR`
  (lift in rig px, capped at 5 in the engine; `B_FOOTL`/`B_FOOTR`
  bones in `rig_engine.c`, via `make_engine.py`). Demo timeline
  steps through the happy section (8.6–12.6); the cycle beat table
  (`rig_cycle.c`) steps in time with the gait / song / dance clocks.
  Verified by eye in the demo (left foot up at t=9.0, right at 10.4,
  left again at 11.8) and in the cycle frames.
- **No white dot in the eye (Task 2).** Removed from the girl's rest
  capture only (`make_girl.py`); the eye stamps never drew white
  (`.` is skipped, not shine). Girl neutral frame: solid dark beads,
  no white in the eye boxes; figure px unchanged (6,584).
- **Big smiley eyes (Task 3).** `rig_char_t.big_happy_eyes = 1`
  (girl only) selects a 6×3 iris-only arch; Mapupu keeps the classic
  4×2 stamp. Verified zoomed-in on a happy frame (t=9.0): clear dark
  arches, no white dot.
- **Slug/Mario grow-back (Task 4) — DIAGNOSED, then fixed.** The
  defect, seen in the delivered v1 videos: during both scene
  grow-backs the world behind the grown-back figure went black and
  MISSION COMPLETE was clipped (Rig2 girl t=184: black background,
  "MT C T" fragments; Mario t=99.5: black dither where the sky and
  bricks should be; Mapupu's Rig2 video did the same). Cause: the
  SDF path resets `s_mask` inside `draw_avatar` every frame, but the
  Rig2 path never did — the mask accumulated every figure position
  from every past frame, so when a scene set `s_fig_mode = 2` the
  show-through check in `spx()` skipped the whole band the figure
  had ever stood in. Fix: `memset(s_mask, 0, ...)` before the
  figure branch every frame (hook 17 in `apply_template.py`;
  `draw_avatar` re-clears it anyway, so the SDF path is unchanged).
  Verified: Mario grow-back t=99.5 (blue sky, cloud, hill, bricks
  intact), Slug t=182.6/184/186 (sunset, tank, bunker, "MISSI"
  stamping in; t=186 matches the SDF frame's scroll-out staging).
- **Gates, re-run for v2.** (a) Rest identity: PASS both (girl
  6,584 px, 0 missing, 0 diffs; Mapupu 5,569 px, 0 missing, 0 diffs).
  (b) Demo equivalence, copy vs original engine: 350/350 frames
  hash-identical for both characters. Vs the pre-change engine:
  Mapupu differs in 144 frames, all t=7.44–13.16 — exactly the
  foot-lift window, nothing else; girl differs in 140 frames,
  t=7.68–13.24 — feet + big happy eyes. (c) Pose sweep: all 596
  cycle poses per character (every 0.4 s sample, with real foot
  values), worst interior **0** for both. In-video census over the
  full 238.4 s: worst **0 enclosed px** for both.
  Harness: `rig2_gates/gate_{a,b,c}.c`; v2 hashes and sweep CSVs in
  `rig2_gates/` (`hashes_*_v2_*.txt`, `sweep_poses_*_v2.csv`,
  `sweep_census_*_v2.csv`). Frames in `verify/rig2_v2/`.

## Verification — Ana Bear Rig2 (2026-12-08)

Deliverable: `ana_firmware_idle_full_238s_rig2_v1.mp4`
(3,327,201 B, 238.4 s, 512×320, 5,960 frames). Character file:
`char_ana_cycle.c` (v4 look: polar bear, off-white fur, light-grey
shading, cream muzzle, blond hair/brows, brown nose, pink dress,
honey pot). Rig2 capture: `engine/char_ana.c` (7,080 figure px).

- **Gates.** (a) Rest identity: PASS — 7,080/7,080 px, 0 missing,
  0 index diffs (41 extra gap-fill px, same order as the girl's 57).
  (b) Demo equivalence, copy vs original engine: 350/350 frames
  hash-identical. (c) Pose sweep: all 596 cycle poses, worst
  interior **0**. In-video census over the full 238.4 s: worst
  **0 enclosed px**. Harness: `rig2_gates/gate_{a,b,c}.c`;
  `hashes_ana_{orig,copy}.txt`, `sweep_poses_ana_v1.csv`,
  `sweep_census_ana_v1.csv`.
- **SDF regression re-run with the final binary**: Mapupu SDF still
  **5,960/5,960 frames byte-identical** to `frames_mapupu5/`.
- **Frames checked from the delivered MP4**: t=10 (MJ — fedora +
  shades, pink dress, blond hair, bear ears with pink inners), 60
  (country — cowboy hat, red guitar, "MAKE A DEAL"), 90 (Mario —
  blue sky, ? block, bricks, pipe, Ana mini under the ? block),
  165 (Slug opening — honey pot on the floor, dark lid + amber pot),
  170 (Slug — sunset bands, blue tank, sandbags, Ana mini with red
  bandana, honey pot in hand firing sparkles), 220 (rock —
  "ROCK IT OUT", sunglasses, mic, pink dress). No tearing or holes.
  Frames in `verify/rig2/ana_rig2_t{10,60,90,165,166,170,220}.png`.
- **Defect found and fixed in v1 (before delivery).** The first
  render had NO cowboy hat at t=60: `hat_skip_ear` was true (like
  Mapupu), but Ana's blond hair is masked `M_EAR` (same bone as the
  ears), so the hat drawing skipped nearly every pixel in the hat
  area. Fix: `hat_skip_ear = false` (as for the girl) — the hat now
  draws over the hair and the ear tips poke out above the crown.
  Only the country section changed on re-render (t=10/90/170/220
  frames PNG-identical to the first render).
- **Ana adaptations.** Honey pot instead of the gun/flower in the
  Slug scene: `floor_item_is_honey` (new flag on `cycle_char_t`;
  `fire_fx` draws the pot — wooden lid, amber pot, drip — at the
  hand and fires the same sparkles). Her rig nose brown (0x8a5a2e)
  and shoe brown (0x5a3a1a) have no fixed home in the template
  palette (those roles are scene-shared / live), so they borrow
  SDF-only indices by RGB match in the remap: nose → `C_IRISB`
  (SDF side effect: brown eyes, correct for a bear), shoes →
  `C_BLUSHD` (SDF side effect: brown blush shade); blond hair
  (rig `C_G1`) → `C_BROW`. No belly badge, no sprout, no nose stamp
  (Rig2 bakes the real brown nose), no rock afro. `scene_flat`
  is true (pink dress stays pink in scenes). SDF head style is
  `HEAD_EARS` (tall fur ears, pink inners); the SDF path cannot
  show her blond hair — the Rig2 path is the shipped figure.

## Known adaptations (girl vs Mapupu)

- No belly badge, no sprout, no red nose, no rock afro (sunglasses
  + mic stay). Feet are black shoes (`C_SHADOW`).
- Dress shading is 4-tone in the wide cycle, 2-tone (`C_BM`/`C_MOUTH`)
  inside scenes (see `scene_flat`).
- In the Slug scene she picks up her flower instead of the gun and
  "fires" sparkles from it; the Mario mushroom, bandana and all
  choreography/timing are unchanged.
- During the two scene grow-backs the mini dissolves into the wide
  figure exactly as Mapupu's does (`erase_figure` / `s_fig_mode = 2`).

## What this template does NOT do

- It is host-side only, and it is **animations only** — no ESP32
  build, no firmware port, no flashing. The firmware port happens
  only after the owner has seen the Rig2 animations and says they look
  good (2026-12-07).
- The SDF path stays the regression gate: the template's Mapupu SDF
  renders byte-identical to the original merged renderer (see
  above). The Rig2 path is a second renderer alongside it, not a
  replacement — the SDF videos and the Rig2 videos are different
  figures of the same cycle and will never match each other.
