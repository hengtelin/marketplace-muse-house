# Character Creation (Rig2 gadget characters)

Executable process for adding a character to the Muse gadget: brief →
rest capture → demo → automated gates → adversarial review loop → Lin
approval → full cycle → firmware card. Host-side until phase 7; no
token use at any phase without Lin's fresh explicit consent for that
build.

Companions: `avatar_generation_system` (generation pipeline) and
`avatar_eval` (standalone similarity×completeness detection/bench;
eval changes need Lin's agreement).

Workspaces: `engine/` (engine + characters),
`cycle/` (238.4 s cycle),
`firmware/` (firmware). Read each README
before touching it. Never hand-edit generated files
(`rig_engine.c` ← `make_engine.py`; `chars/*/rest_shape.h` ←
`make_<name>.py`; `rig_cycle_engine.c` ← `make_rig_cycle_engine.py`).

**Core rule: automated gates are necessary, not sufficient.** Census
counts enclosed holes; Lin's eye catches silhouette, face, and style
defects the metrics miss. **Animation quality and source likeness are
separate hard gates.** A smooth character with the wrong body is a
fail, as is an accurate rest pose that tears in motion. No preview
goes to Lin until a fresh-context reviewer has passed both (phase 4).

## Phase 1 — Brief + reference

Record before drawing anything:

- Name (Lin's exact label for the card) and one-line concept.
- **Multi-keyword reference pull (Lin, 2026-12-27):** pull
  multiple references via different keywords (pixel sprite /
  chibi Q版 / 3DS / idle game / Game Boy / plush sticker), build
  labelled reference sheet, choose one primary measurement basis.
  **First draft: present 4 variants for user to choose** direction
  4 drafts from 4 different references (Lin 2026-12-27 「四个设计来自四种不同的reference」): face geometry per reference, face-zoom diversity check; identical template faces = redo. Actual reference images (not just labels/descriptions) must accompany the 4 drafts: labelled ref-vs-design sheet, each design beside its own reference on white, with source links (Lin 2026-12-27 「对应的原图也给我看看」).

  before iterating chosen one (reviewer scores inform only).
- Reference image/description. Look at the actual reference; list the
  features that must survive at 256×160 (silhouette, ears/hair, face,
  signature detail, colours) and what may be simplified.
  **Prefer a reference form close to device capability (Lin,
  2026-12-27): pixel sprite, Q版/chibi/ED form, 3DS/DS/Game Boy
  sprite, idle-game form, flat sticker/plush — in that order —
  before general official/realistic art.** Measure proportions
  from that form; record reference form, source, and any deviation
  the form introduces vs canonical design in the brief.
- **Measured source proportions — numbers, not adjectives.** Record
  at least body width vs head/hood width, body width vs body height,
  total limb span vs head width, arm angle and visible length, leg
  form/notch depth, face width/height, ear/hair size, signature
  feature size/count, and badge/emblem size/position. State the
  coordinate basis or ratios so the reviewer can repeat the check.
  These measurements are design constraints, not inspiration.
- **Deviation register.** Any deliberate departure from the source
  (proportions, limb placement, feature count, stroke style, colours,
  prop) is recorded with its reason before drawing. The reviewer may
  flag and explain a deviation but may **not accept it**; only Lin can
  approve it. An unflagged deviation invalidates a PASS.
- **Templates first (Lin, 2026-12-19).** Every new character starts
  by trying the proven templates in `references/templates.md`
  (visual sheet `references/template-sheet.png`) — **Ana Bear (T1)
  first for cute animal/mascot sources**, Human girl/boy (T2/T2b)
  for humans, Chubby Mapupu (T3) for wide/hooded, Sketchy (T3b) as
  marker style on T3. Render quick rest candidates on the 2 most
  plausible templates (skeleton/landmarks/nubs/skin bands inherited
  unchanged; only palette, ears/hair, face, outfit, badge, prop
  change), compare side by side with the reference, and record the
  tries + winner in the brief before refining. Keep the template's
  **short arms** — thin/long bespoke arms are a known failure (Eous
  B); if arms read wrong, switch template, don't hand-draw arms.
  Totoro/cheeked mascot bespoke bodies and SDF Mapupu are not templates.
- **Standard body frame (Lin, 2026-12-08).** The brief must pick one
  of two proven frames; most characters reuse a frame and change only
  details and art style:
  (a) **Chubby Mapupu frame** — `char_mapupu.c` proportions, skeleton,
  landmarks, and mask structure (wide chubby body, tall ears/hood);
  (b) **Little Girl / Ana Bear frame** — `char_girl.c` / `char_ana.c`
  proportions, skeleton, landmarks, and mask structure (slim
  humanoid/animal body).
  Reuse means inherit the frame's proportions, pivots, nubs, skin
  bands, and mask part structure as the starting capture; change only
  palette, outline/fill treatment, face, hair/ears, badge/emblem,
  prop, and signature features. The frame choice itself is checked
  against the measured source proportions in the likeness gate: a
  wide chubby source takes the Chubby frame, a slim humanoid source
  takes the girl/Ana frame — picking the wrong standard frame is a
  likeness fail, not a simplification. A **custom body frame** is
  allowed only with an explicit recorded reason in the brief and is a
  flagged deviation needing Lin's approval; animation safety or
  convenience is not a reason to silently change proportions (that
  was the Sketchy v12 failure), and neither is it a reason to invent
  a bespoke body when a standard frame matches the source (Sketchy
  v20's custom wide body passed both gates but cost many rounds —
  she is literally Mapupu in marker, so the Chubby frame was the
  correct, simpler base).
- Prop (14×6 template) and floor item. **Check prop anchoring
  before drawing**: read the engine's floor-spot/hand-anchor math and
  a working character's nub geometry; place nubs/body width so the
  prop is gripped at catch/wave and its floor spot clears the feet.
  A prop that floats on belly/cheek/badge is a blocker, and no
  metric measures it.
- Palette plan in the 32 role colours (`rig.h` enum). **One
  white/tint family**: body tint, face, teeth, badge interiors must
  read as one material; three different whites is a defect.
  Proportions: start from the chosen standard frame's skeleton,
  landmarks, and mask structure (above), and the visible silhouette
  must follow the measured source proportions — if the frame and the
  source disagree, that is either the wrong frame or a flagged
  deviation, never a silent distortion of the frame. Animation safety
  is not permission to silently narrow
  the body, lower horizontal arms, merge leg lobes, or otherwise make
  the character easier to warp. If source proportions threaten arm/
  face crossing, prop anchoring, or mask tearing, solve the mask
  layering, pivots, nub placement, and fill roles — or flag the exact
  deviation for Lin before presenting it as a candidate. Note risky
  styles up front: **outline-only / light-fill characters warp badly**
  (see Lessons) — plan a ≥3 px **silhouette ring** and/or a pale
  tint fill from the start, not as a later fix. Internal strokes on
  rigid head parts (grin, badge, sprout) stay ~2 px; ≥3 px there
  drowns the detail.
- Baked vs overlay: which facial features are baked into the capture
  (e.g. a signature grin) and how the engine's happy/blink overlays
  interact (mouth stamp position, `big_happy_eyes`, white eye dots —
  default: none). If a grin is baked, park the stamp invisibly and
  prove one-mouth on the happy frame. The stamp patch is ~7×5 px —
  if it exceeds one tooth, parking inside the grin clips teeth;
  park it in plain fill (e.g. forehead) with `C_MOUTH` = fill
  colour instead. Note every other consumer of `mouth_x/mouth_y`
  (cycle path) and re-check in phase 6.
- Motion limits inherited from the rig: head ≤0.10 (0.18 only in full
  bend), no full bend, hands never touch (toss transfers), feet step
  via `footL/footR`.

## Phase 2 — Rest capture + landmarks

1. Start from the chosen standard frame's capture structure (Chubby
   Mapupu or Little Girl/Ana Bear — its proportions, skeleton,
   landmarks, mask part structure); copy the newest `make_<name>.py`
   structure for the drawing machinery and restyle the frame's body
   in the new art style with PIL on the 256×160 stage (palette
   indices + part mask together). A from-scratch body is a custom
   frame: flagged deviation, Lin's approval required (phase 1).
   One continuous silhouette; avoid stacked primitives that read as
   separate pieces (earmuffs, helmet domes, stray strips). Shading
   strips must sit at silhouette edges or not exist — a strip inside
   the face reads as a line, not shading.
2. Generate `chars/<name>/rest_shape.h` + `landmarks.json` +
   `rest_preview.png`. Keep the figure inside the stage, floor
   y≈152.
3. Measure landmarks off the capture: eyes, face centroid, mouth
   centroid (→ `mouth_x/mouth_y`), pivots, nubs, skin bands. Inherit
   the chosen standard frame's skeleton/landmarks (Chubby Mapupu, or
   girl/Ana) unless a restyled detail measurably moves a landmark
   (e.g. wider-set dot eyes); state any deviation from the frame.
4. Write `char_<name>.c` (palette, landmarks, prop rows + `prop_ch`,
   `big_happy_eyes`). Wire into `rig.h`, `anim_generic.c`,
   `render_generic.py`, `census_check.c`. Touch no other character.

## Phase 3 — Demo render + automated gates

Render `previews_<name>_v<N>.gif` (14 s, 350 frames, 512×320).
**Every render gets a new versioned name; never overwrite.** Then
all of:

- **Rest identity:** 0 rest px missing, 0 index diffs vs capture
  (gap-fill silhouette additions reported separately; floor
  line/prop additions inside the bbox identified as such).
- **Mask connectivity:** the rest mask is exactly one connected
  component (assert in the capture script). Census cannot see a
  disconnected appendage, and an appendage enclosing a pocket
  against the body reads as an interior hole — check both.
- **Census:** freshly compile `census_check.c` (stale binaries lie —
  one reported 0 over a real 48 px hole, and a stale binary later
  reported another character's hole as the candidate's) and run the
  loop. **Gate evidence must show the exact compile+run command and
  output naming the character**; a bare "census 0" claim is not
  evidence.
  interior = 0 at every sampled t, including the deep-lean window
  (t=6.4–7.6). A known demo-only exception must be named with its
  size/location, never silently passed.
- **Motion-quality metric** (`rig-generic/motion_quality.py`) over
  **all** demo frames, not sampled stills. Per frame at rig
  resolution: (a) notch/tear count — background px inside the figure
  bbox with ≥3 figure neighbours; (b) outline continuity — share of
  silhouette-boundary px in outline colour vs fill colour (broken
  outline = fill-coloured boundary); (c) silhouette flicker —
  frame-to-frame mask symmetric difference. Report worst frame
  (with time), mean, and p95 per metric, and compare against a
  solid-fill control character (Ana/girl demo) run through the same
  script. The reviewer agrees the pass threshold from this evidence;
  a candidate materially worse than the control on (a) does not
  pass, whatever census says. (b) is a **within-character** metric:
  a control whose dress/hair edges classify as fill is not a valid
  (b) baseline. Toggle/flicker: compare mean/p95 and second-worst
  against the control; the single worst frame is often the engine
  head-clamp limit switch (0.10→0.18 at t≈5.92, back at 7.92) for
  every character — annotate it, don't threshold on it alone.
  Mean/p95 >2× control is a fail unless frames show a benign cause.
- **Diff-only verification** for every fix round: pixel diff vs the
  previous version confined to the intended region (count + bbox);
  anything outside is a regression to explain.
- **Light-background readability:** rest frame composited on Mario
  sky `#5B84DD` and a paler sky `#9FD3F5`; figure must read on both.
- **Loop seam:** first/last frames and the restart point checked;
  no snap.
- Frames pulled from the **delivered GIF itself** (rest, happy
  t≈9.0, dance, lean t≈6.8, worst-metric frame), face zoomed.
  Stills from intermediate renders prove nothing about the file.
- **Sampled-frame inspection (Lin, 2026-12-21): every animated
  preview must be inspected via sampled frames before delivery.**
  Builder extracts a contact sheet of sampled frames across the
  whole loop (at least every ~0.5 s plus worst-metric/lean/arm-
  raise windows), visually inspects each sampled frame for mask
  leaks (body chunks dragged by arm/ear/tail bones), tearing,
  shear, detached parts, face stamp artifacts, and ground
  penetration, and fixes defects before showing Lin. Explicitly
  check appendage roots follow their bone (tail root/base moves
  with tail, ear roots with ears, glove outlines have no extra
  rendering lines/stray strokes) at zoomed crop scale — Lin caught
  both on 2026-12-21 after sampled inspection missed them.
  Reviewer
  independently re-samples from the delivered GIF. A GIF that was
  only generated, not frame-inspected, is not deliverable.
- **Likeness evidence pack:** side-by-side crops with the reference
  beside the delivered GIF's rest frame and key motion frames
  (lean/dance/happy or worst-metric frame), at comparable scale and
  orientation. Include the phase-1 measured ratios beside the same
  ratios measured on the candidate. The builder prepares evidence;
  the reviewer independently checks it rather than trusting labels.

## Phase 4 — Adversarial review loop (mandatory)

Roles: **builder** (made it) and **reviewer** (fresh-context
subagent, never the builder, given the brief, reference, GIF path,
gate numbers, and this checklist — not the builder's conclusions).
Coordinator runs the loop; builder and reviewer do not grade their
own work.

Reviewer checklist — every item judged from frame evidence pulled
from the delivered GIF, with zoomed crops saved and cited:

1. Silhouette smoothness + gaps across the loop: worst-metric frames
   AND worst-by-eye frames (lean, dance, arm raises, and the
   **stretch window t≈12.4–13.0 where arms cross the face** —
   sustained ~0.6 s, check dense frames, not one still); outline
   continuous, even thickness, no notches/tears at arm/body and
   leg junctions, no arm speckle/confetti over the face, grin and
   eyes never eaten, no rectangular mouth stamp appearing.
2. Face zoom: eyes, brows, nose, mouth correct; no stray lines,
   strips, clips, or leftover primitives; hair/ears one continuous
   shape, one colour unless designed otherwise, smooth top.
3. Expression overlays: happy frame one mouth (no double grin),
   smiley eyes readable, blink clean, nose intact.
4. Prop on floor at rest (clear of feet, recognisable) and gripped
   at catch/wave: engine draws prop after the figure at paw+(±1,+7),
   so literal hands-over is impossible — grip = paw bottom
   overlapping prop top rows, prop never floating on
   belly/cheek/badge. Prop reads at size.
5. Feet step in time (**visible** alternating lift off the floor
   line in dense happy-section frames — body bob with planted feet
   is a fail; measure lowest foot row L/R per frame, excluding
   floor line/prop columns); shoes/toes match, claws present if
   briefed.
6. Detail warp: badge/dress/hair/ears survive lean and dance
   without distortion that reads as damage.
7. Loop seam + no frame snaps; figure stays on stage.
8. Light-background readability (phase 3 composites, eyeballed).
9. **Source-likeness comparison (hard gate):** place the reference
   beside the rest frame and key motion frames (side-by-side crops
   cited as evidence) and score feature by feature: overall
   proportions/silhouette, body width/height, ears/hair, face shape
   and placement, signature detail, badge/emblem, arm angle/length,
   leg/foot form, colours/material, and prop. Compare measured
   ratios, not just impressions. Each feature is `match`, `minor
   simplification`, or `deviation`. A deviation may be explained but
   cannot be reviewer-accepted; it must be flagged for Lin with the
   reason and visual consequence. Wrong body proportions or limb
   placement is a likeness FAIL even if every animation metric is
   clean. The scorecard must also judge the **frame choice**: does
   the chosen standard frame (Chubby Mapupu vs Little Girl/Ana Bear)
   match the source's measured proportions, and is any custom frame
   or frame distortion flagged for Lin rather than silently absorbed?
10. Gate numbers sane: census 0, rest identity exact, motion
    metric vs control within the agreed threshold.

Verdict: **PASS only if animation quality AND source likeness both
pass**, or a defect list — each defect with frame time, zoomed crop
path, and what "fixed" would look like. The verdict must include the
feature-by-feature likeness scorecard and a separate flagged-
deviation list for Lin. **A PASS with unflagged deviations is
invalid.** Vague praise is not a pass; unexamined checklist items
are not a pass.

Loop: builder fixes → new versioned GIF → gates re-run → reviewer
re-checks (full checklist, not only the fixed items — fixes regress
neighbours). **Explore in parallel (Lin, 2026-12-20): each round
generates 4 variants spanning the design space (e.g. proportions /
face / ears / accessory axes), fresh reviewer subagents score all
4 (likeness + animation + cuteness, numeric), and the next round
breeds from the winner(s) — better space exploration than serial
single-candidate patching.** **Iterate until the reviewer
converges (PASS), max 5 rounds (Lin, 2026-12-19).** Do not stop early at a merely
presentable candidate, and do not deliver to Lin as done before
reviewer PASS. Still failing after round 5 (not converged):
escalate to Lin with remaining defects stated plainly and the best
candidate attached. Never present a known-defective preview as
done, and never let a metric pass overrule a visible defect.

## Phase 5 — Lin approval

Send the passed demo + one-line summary of what was verified and
every flagged deviation needing his decision. Lin
corrects single attributes; each correction loops phases 2–4
(diff-only verified, reviewer re-checks) under a new versioned
name. A terse "Ok" beside new questions is not approval; wait for
closure ("looks good", "make this our Nth card", explicit go)
before cycle/firmware work. If Lin's eye keeps rejecting a visual
after several rounds, stop patching single attributes: get a fresh
review against the reference and re-derive the shape simply (the
girl's hair only settled after this).

## Phase 6 — Full cycle video + gates

After approval only. Add `char_<name>_cycle.c` to the template
(palette, head style, 12×14 Mario/Slug minis, floor item), render
the 238.4 s Rig2 cycle (`./anim_template <name> <dir> rig2`,
5,960 frames, 512×320, H.264 25 fps), distinct versioned name.
Gates: rest identity 0 diffs; demo equivalence 350/350
hash-identical; pose sweep 596 cycle poses, worst interior 0;
in-video census worst 0 enclosed px; Mapupu SDF regression
5,960/5,960 byte-identical. Verify from the delivered MP4 at
t=10 (MJ), 60 (country), 90 (Mario), 170 (Slug), 220 (rock) —
costumes/hats actually render (a mask flag once ate a cowboy hat),
prop/floor item correct, no tearing. Reviewer spot-checks these
five frames against the checklist items that apply.

## Face profiles — inheritance + opt-in (Lin, 2026-12-19/20)

Voice expressions are **opt-in per character**, never inferred.
A character declares ONE named profile, inherited from its
template by default, plus sparse overrides only where it differs:

```c
.face_profile = FACE_PROFILE_SQUINT_B2,
.face_overrides = { .mask = FACE_OVR_BROW, .brow_strength = 0.6f },
```

Profiles: `legacy` (no voice stamps; undeclared default),
`arc` (Chubby/Mapupu rig), `squint_b2` (Ana/Girl 咪咪笑眼; B2 is
the canonical squint geometry — thin single-stroke arc, width
capped 6, arch matching the original 6x3/2px happy arc; there is
no B1 shallow variant, do not reintroduce it), `flat_deadpan`
(Ellen), `ring` (Bangboo large ring eyes, legacy voice),
`eyes_only` (Sketchy baked grin). Override fields: flags
(eyes/mouth), eye_role (0 = sample baked eye colour; declare a
role only when that palette slot really is the eye, never assume
C_IRIS), brow_strength, listening/thinking scale, arch_depth.

The exporter resolves inheritance and flattens to the skippable
FACE_PROFILE TLV 0x8003 (plus legacy FACE/FACE1 TLVs old firmware
can represent; squint degrades to arc voice faces there). SD
characters CAN declare squint_b2. Unknown profile ids fall back
to legacy on device, never reject the character.

Declaration is allowed only after five-state validation (rest /
listening / thinking / speaking / error rendered and inspected,
census 0, rest byte-identical): mouth stamp must land on the
baked mouth (exporter refuses a mouth declaration with no valid
spot), eyes must keep identity colour/shape. No-mouth characters
(Bangboo) and outline-grin characters (Totoro/Sketchy) stay
legacy/eyes_only until individually migrated. Chubby/Sketchy keep
their current faces; legacy undeclared characters never get
voice stamps.

## Phase 7 — Firmware card + tokenless build

After cycle gates. Registry entry in `S_CHARACTERS[]` (Lin's exact
name), NVS character range extended (old values carry over),
character grid lays out the new count. Gates: SDF regression
5,960/5,960; rest identity all Rig2 characters; preview gate for
every card (previews differ, live frame hash identical before/after
preview renders); NVS round-trip incl. the new value and clamping;
host `-Wall -Wextra -Werror` clean. Build **tokenless** (verify
three ways: `CONFIG_GADGET_SDK_TOKEN=""`, "No SDK token" warning,
zero `mgst_` strings in the merged binary), distinct versioned
`.bin` name + byte size + SHA256, README updated with verify list.
State what is still device-only (real screen rendering, tap
targets, page-open time, frame time under load, reboot
persistence). Tokened build = separate step, fresh explicit
consent, scope stated.

## Lessons learned (why the loop exists)

- **Girl hair, ~10 rounds (2026-12-05/06):** shoes, band, clips,
  hat, side hair, two-tone colour, flat top, part — Lin caught each
  one. A fresh subagent review + a simple reference photo broke the
  stall in one round. Hence phase 4 and the phase-5 escape hatch.
- **Ana forehead strip (2026-12-08):** a light-grey shading strip
  inside the face read as a vertical line; a zoom check looked at
  the frame and missed it; Lin caught it. Hence checklist item 2
  and the phase-2 shading rule.
- **Sketchy outline gaps (2026-12-08):** 2 px outline + white fill
  passed census (interior 0) while the silhouette broke up in
  motion — majority-colour gap fill erases thin outlines, and white
  interiors make every break visible. Hence the motion-quality
  metric, the outline-continuity check, and the phase-1 warning:
  outline-only/light-fill designs need ≥3 px outlines and/or tint
  fill, verified in motion, not at rest.
- **Census is not sufficient** in general: it counts enclosed
  holes, not edge notches, outline breaks, flicker, or style
  defects. Metrics narrow where to look; the reviewer's eye decides.
- **Sketchy patch rounds v5/v6 (2026-12-08):** patching the wide
  (120 px) body fixed torso tears but arms still dissolved over the
  face in the stretch window, the marker prop was never held
  (nubs inside a wide torso), and grin teeth went pointed/lavender.
  Lin ordered a full recreation via this skill. Lessons encoded
  above: proven proportions first, prop-anchor check in phase 1,
  stretch-window dense check, one white family, census evidence
  with command+output, toggle threshold vs control.
- **Sketchy v12 wrong-body PASS (2026-12-08):** the recreation used
  narrow Ana/girl proportions and hanging arms for animation safety;
  the reviewer listed "Ana proportions" as an accepted deviation and
  passed it without a dedicated source-vs-result comparison. Lin
  immediately saw the body did not look like the wide pear torso,
  horizontal wing arms, and split leg lobes in the drawing. Hence
  measured phase-1 proportions, the side-by-side likeness scorecard,
  and the rule that only Lin can accept deviations.
- **Sketchy v20 custom body (2026-12-08):** the likeness recreation
  built a bespoke wide pear body with wing arms; it passed both
  gates but took rounds v13–v20 of mask/prop/floor fixes. Lin's
  direction afterwards: reuse a standard body frame — Sketchy is
  Mapupu drawn in marker, so Chubby Mapupu's frame with sketch art
  style/details is the simpler creation path, and most characters
  should reuse the Chubby or girl/Ana frame. Hence the phase-1
  standard-frame rule.
- **Stale binaries and reused filenames** have both produced false
  passes and flashed old builds. Freshly compile checkers; every
  file/preview gets a distinct versioned name + size/hash; verify
  from the delivered file, and pixel-diff to prove a change applied.
- **Per-character caches** (`done_ch`): a process rendering two
  characters once gave the second the first's skin/palette. When a
  character looks wrong only after another, suspect shared state
  before float/libm differences.

## Rig framework v2 beta (held props + squash, 2026-12-15)

v1 is the stable default; v2 is opt-in per build
(`CONFIG_MUSE_RIG_V2_BETA`, default off) and per pose (zero fields =
v1 pose). Held props are per-hand sprites with attach point, angle,
scale, offset and z-order; squash is a root scale about the ground
pivot, clamped to ±0.15. Before enabling v2 for a new character or
scene, run a squash-sweep census (interior holes must stay 0 across
the envelope with props held) — SD-style captures vary (Totoro clean
to +0.05 stretch; thin-outline captures can open holes). Design doc:
`docs/design/rig-v2-beta.md` in the character repo.


**Reference quality gate:** score references pre-generation (device-close/front/full-body/face/clean-bg/silhouette/resolution/occlusion/palette rubric in avatar_generation_system §1.3b); >=8 primary, <6.5 reject, side/head-only/clutter hard-reject. Log rejected refs too — they are OPD teacher-label data (fixed-budget generation+eval per ref, student distills reference quality; see avatar_generation_system §1.3b).

**Reference ranking (Lin, 2026-12-27):** ranking scope for now — pull ~100 refs, score, dedupe, MMR-select diverse top4 (max 1/form); absolute calibration later. Pipeline `(local reference-quality workspace, not in repo)/rank_refs.py`, detail in avatar_generation_system §1.3b.

## Completeness auto-fix + Lin-defect feedback (Lin, 2026-12-27)
「animation completeness应该是自动检测自动解决的。以后我再发现有问题的都需要反馈系统修复eval」
Phase 3/4 gates are a loop, not a report: detect completeness
defects (junction gap, detached, lean contact, landmark delta,
arm/glove duplication, census, speckle) → apply avatar_eval
auto-fix catalogue → re-render + full re-eval until pass or
5 rounds/escalate. A candidate with a known completeness defect
is not deliverable as a flag for Lin to catch. Every defect Lin
finds that eval missed must, same task, become a bench negative
case + detector + autofix rule (avatar_eval) before the next
candidate is delivered.
