# Rig — generic capture-driven body engine

Rig2, generalised: the engine no longer knows Mapupu. A character is
just data (`rig_char_t` in `rig.h`):

- a rest capture — palette indices + part mask, cropped to its bbox
- a palette (32 role colours, same indices for every character)
- landmarks measured off that capture: ground/pelvis/chest/neck pivots,
  shoulder pivots, arm nubs, eye positions, skin-band y thresholds
- a 14×6 prop template it can pick up and toss between hands

Everything else lives in `rig_engine.c` and never changes per
character: forward-splat warp with 2-bone skinning, gap fill stages
1–4, head cap (≤0.10, 0.18 only in a full bend), face overlays,
demo timeline, and `rig_census()` solidity checking.

## Characters

- `char_mapupu.c` — Mapupu, prop = gun. Rest capture from the
  t=24.2s walk-home frame; landmarks measured 2026-10-22.
- `char_girl.c` — a girl with short black bob hair, pink ribbon clip,
  red dress; prop = a pink flower. Rest capture drawn by
  `make_girl.py` (`chars/girl/rest_shape.h`, `landmarks.json`).
- `char_ana.c` — Ana Bear, a female bear with blond hair (the owner
  2026-12-07), a polar bear since v3: white off-white fur with
  light-grey shading, cream muzzle, pink inner ears, round bear ears,
  shoulder-length blond hair with straight bangs, soft pink dress,
  brown shoes; prop = a honey pot (amber jar, wooden lid, dipper
  stick, honey drip). Rest capture drawn by `make_ana.py`
  (`chars/ana/rest_shape.h`, `landmarks.json`). Same skeleton as the
  girl (same pivots, eyes, bands, floor_y 152); mouth measured off
  her own capture (128.0, 91.3 → mouth_y 91.5). Rest 81×125,
  7,080 figure px. `big_happy_eyes = 1`, no white eye dot.

To add a character: draw / capture its neutral pose as indices+mask,
measure its landmarks, write one `char_<name>.c` (~60 lines). No
engine changes.

## Build / render

```
python3 make_engine.py          # regenerates rig_engine.c from Rig2 v5
python3 render_generic.py mapupu previews_mapupu_generic.gif
python3 render_generic.py girl   previews_girl_v1.gif
python3 render_generic.py ana    previews_ana_v4.gif
cc -O2 -Wall -I . census_check.c rig_engine.c char_mapupu.c char_girl.c char_ana.c -lm -o census_check
./census_check ana              # interior holes per 0.4s over the 14s loop (also: girl, mapupu)
```

## Verification (2026-12-05, updated 2026-12-07)

- Mapupu through the generic engine vs Rig2 v5 demo GIF:
  **0 px diff over all 273 stored frames** — the refactor changed nothing.
- Girl demo loop (proper mask census, not the RGB approximation):
  **interior = 0 at every sampled t except the deep-lean window**
  (t=6.4–7.6, 45–48 px at [89..101, 123..128]) — that hole is the
  demo-only lean (waist −0.46, sink 10), pre-existing since the v12
  capture; the cycle never hits it. The RGB census max of 88 at
  t≈5.8s is negative space (arm/dress pocket + under-dress pocket,
  visible ≤61), not a figure hole. (The old "0 at every sampled t"
  claim predates the v12 capture; the stale prebuilt `census_girl`
  binary still reports 0 there — recompile `census_check.c` fresh.)
- Girl neutral frame vs her rest drawing: identical by construction
  (engine splats the captured pixels at rest).
- **Ana Bear demo v1 (2026-12-08): `previews_ana_v1.gif` (567 KB,
  271 stored frames, 512×320).** Rest identity: 0 rest pixels missing
  from the rendered neutral frame (additions are gap-fill outline px
  at the silhouette, ~106 rig px — same phenomenon as the girl's
  +73). Demo loop census (freshly compiled `census_ana`):
  **interior = 0 at every sampled t, including the deep-lean window
  (t=6.4–7.6)** — cleaner than the girl, whose lean opens 45–48 px.
  Feet step in time (left up t=9.0, right up t=10.4, left again
  t=11.8, verified zoomed-in); happy frame t=9.0 shows the big
  6×3 smiley arches and one grin on her measured mouth (91.5), 0
  white px in the face region (no eye dot); the honey pot renders
  on the floor at rest and in hand through the lean. Frames pulled
  from the delivered GIF itself (rest, happy t=9.0, dance t=5.2)
  match the PPM renders by hash.
- **Ana Bear demo v2 (2026-12-08): `previews_ana_v2.gif` (565 KB,
  350 frames, 512×320).** The owner's two corrections: (1) nose is now a
  ROUND ellipse (was a dark 8×5 rectangle) in a lighter warm brown
  #8A5A2E (was #2A1A12); (2) eyebrows are now the same golden blond
  as her hair, G1 #D9A441 (was dark #2A1A12) — verified readable
  against the tan fur in a zoomed-in rest frame, so no darker blond
  was needed. Verified as a diff-only change: v1→v2 rest-frame diff
  is 432 scaled px (108 rig px), bbox x114–142 y72–89 — nose + brows
  only (54 rig px brows, 42 px nose ellipse, 12 px muzzle showing
  through the ellipse corners); same 432 px on GIF frame 0, and 404
  px on the happy frame (t=9.0) in the same region. Demo loop census
  (freshly compiled `census_ana`): **interior = 0 at every sampled
  t.** Figure px unchanged at 7,080; mouth centroid unchanged
  (128.0, 91.3).
- **Ana Bear demo v3 (2026-12-08): `previews_ana_v3.gif` (597 KB,
  271 stored frames, 512×320).** the owner: make her a polar bear. Fur is
  now off-white #F4F1E8 (not pure white, so it reads on light skies),
  shading light grey #D2D4D8 (face right strip, ear bottoms, forearm
  lowers, outer leg strips), muzzle stays warm cream #FFE8C8, inner
  ears are now soft pink BLUSH #F6A49B (reads on white fur). Unchanged:
  round lighter-brown nose #8A5A2E, blond hair and blond brows
  #D9A441, dark bead eyes, pink dress, brown shoes, honey pot.
  Verified as a diff-only change: capture index diff is 284 px —
  162 SKIN→SKIND (the shading) + 122 SKINL→BLUSH (inner ears), mask
  byte-identical, no other index touched; rendered rest-frame diff is
  exactly 1,455 rig px (1,333 fur + 122 inner ears), all inside the
  figure bbox, and the only v2 colours at changed px are tan fur and
  cream muzzle. Light-background check: rest frame composited onto
  the Mario sky #5B84DD and a paler sky #9FD3F5 — the figure reads
  clearly on both (dark outline + dress + hair do the work); blond
  brows still read against the white face in a zoomed-in check, no
  darker blond needed, and no extra outline was added. Demo loop
  census (freshly compiled `census_ana_fresh`): **interior = 0 at
  every sampled t, including the deep-lean window.** Figure px
  unchanged at 7,080; mouth centroid unchanged (128.0, 91.3). Rest
  and happy (t=9.0) frames pulled from the delivered GIF itself.

- **Ana Bear demo v4 (2026-12-08): `previews_ana_v4.gif` (589 KB,
  350 frames, 512×320).** the owner: the v3 forehead had a strange vertical
  line. It was the v3 face shading — a 4×12 px light-grey strip
  (`rect([144, 71, 147, 82], SKIND, M_FACE)` in `make_ana.py`) just
  inside the right edge of the face — which read as a line across the
  forehead instead of as shading. Removed it; the face is now plain
  off-white fur, defined by the hairline, the muzzle and the outline.
  The other v3 shading stays (ear bottoms, lower forearms, outer leg
  strips) — checked on the pulled full rest frame, it sits at
  silhouette edges and reads as shading, not lines. Verified as a
  diff-only change: v3→v4 rest-frame diff is 192 scaled px (48 rig
  px), one colour pair only — light grey #D2D4D8 → off-white fur
  #F4F1E8 — bbox exactly the old strip (stage x144–147, y71–82);
  happy frame (t=9.0) diff is the same 192 px in the same region.
  Figure px unchanged at 7,080; mouth centroid unchanged (128.0,
  91.3). Demo loop census (freshly compiled `census_ana_v4fresh`):
  **interior = 0 at every sampled t, including the deep-lean
  window.** Zoomed forehead frame pulled from the delivered v4 GIF:
  the line is gone, the face reads clean.

## Changes (2026-12-07, the owner's four fixes — girl v13)

- **Per-character cache rebuild (`done_ch`, 2026-12-08).**
  `build_skin` / `build_pal` / `prop_floor_spot` used to cache once per
  process (`static bool done`). A process rendering Mapupu then the girl
  gave the girl Mapupu's skin, palette and prop spot — that was the
  whole host-vs-QEMU lean mismatch (1430 vs 1645 px), not a float-lib
  difference. The guards now rebuild when `CH` changes (`done_ch`).
  The template generator used to do this rewrite; it lives in
  `make_engine.py` now, so every consumer gets it — including the
  firmware's Settings picker, which switches characters at runtime.
  Verified: girl-after-Mapupu in one process == girl alone (7/7
  sampled times, incl. the lean), and single-character demos are
  unchanged (350/350 frames identical per character). The shipped
  firmware was never affected — its `rig_cycle_engine.c` already
  carried `done_ch`. The real libm difference is tiny: QEMU v2 cycle
  poses match host 595/596 per character, the 2 exceptions being
  single-pixel ±1ulp `sinf`/`cosf` differences.
- **Feet that dance.** `M_FOOT` pixels used to bind to `B_ROOT`
  (planted), so both feet stayed glued to the floor. They are their
  own bones now (`B_FOOTL`/`B_FOOTR`), driven by `pose2_t` fields
  `footL`/`footR` (lift in rig px, 0 = planted, capped at 5 so the
  shoe never leaves the leg it overlaps, plus a small outward step).
  Demo timeline steps through the happy section (8.6–12.6, alternating
  lifts); the cycle beat table in the template steps in time with the
  gait / song / dance clocks. Engine-level, not a one-character hack —
  Mapupu gets it too.
- **No white dot in the eye.** The girl's rest capture had a 2×2
  white glint in each eye (`make_girl.py`); removed. The happy/blink
  eye stamps never drew white — `stamp_head` skips `.` cells, so the
  `.` in `HAPEYE`/`SHUT` is transparent, not shine.
- **Big smiley eyes.** The old 4×2 happy-eye stamp was barely
  readable at 512×320. Characters with `big_happy_eyes = 1` in
  `rig_char_t` (the girl) get a 6×3 arch (`HAPEYE2`) in iris colour
  only; Mapupu keeps the classic stamp, so her demo is unchanged
  except for the feet. `make_engine.py` regenerates `rig_engine.c`
  from Rig2 v5 with these transforms — edit the script, not the
  generated file.
- **Known, not fixed:** in the 14 s demo the happy grin is stamped
  at the hardcoded spot (128, 95.5) — Mapupu's mouth — while the
  girl's mouth sits at y≈92, so her grin lands ~3 px low and the
  original mouth shows above it. Pre-existing in v12. The cycle
  path already uses the measured mouth centroid, so the full-cycle
  videos are unaffected. Fixing the demo spot is a separate small
  change (and must keep Mapupu's demo byte-identical).
