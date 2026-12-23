# Character engine (Rig2)

Status: verified host-side (rest identity, census, motion metric,
reviewer loop); on-device frame time hardware-gated. Beta.14
adds KEYS2B-gentle idle keys + opt-in spiral error
face (below; board check owed). Process:
[../../skill/character_creation/SKILL.md](../../skill/character_creation/SKILL.md)
— read it first; this doc is the invariant summary, not a
replacement.

## Requirements

- R1. Characters are data: rest capture (palette indices + part
  mask) warped by a shared skeleton; rest pose renders identical
  to the capture.
- R2. Most characters reuse a standard frame — Chubby Mapupu or
  Little Girl/Ana Bear — changing details/art style only.
- R3. Full 238.4 s idle cycle (stands, dances, songs, scenes) is
  character-agnostic choreography; Rig2 idle-only in v1, SDF
  Mapupu remains the talking fallback.
- R4. Stage geometry is 128×80 grid / 320×200 canvas everywhere,
  previews included — never a square stand-in.

## Invariants

- I1. Automated gates are necessary, not sufficient. Census counts
  enclosed holes; it missed silhouette-edge tears and a wrong-body
  PASS. The adversarial reviewer loop + likeness gate are
  mandatory. Origin: Sketchy Mapupu v4/v12.
- I2. Likeness deviations are flagged for the owner, never
  reviewer-accepted; PASS with unflagged deviations is invalid.
  Origin: reviewer silently accepted wrong proportions.
- I3. Motion limits are spec: no full bend (rotate/tip), hands
  never touch (toss transfer), head rotation ≤0.10 (0.18 only in
  full bend). Origin: head 0.30 alone opened a 39 px slit.
- I4. Census `MAX interior = 0` over the whole demo loop,
  freshly compiled census binary (stale binaries misled before).
  Shipped Little Girl demo-lean 48 px is a documented legacy
  exception; new characters must be 0.
- I5. Every preview/firmware file gets a distinct versioned name
  + size/hash; verify the delivered file's own frames. Origin:
  reused names flashed old builds / showed cached renders.
- I6. Generated files are never hand-edited (`rig_engine.c`,
  `rest_shape.h`, cycle engine) — change the generator.
- I7. Never claim an animation fixed without watching the full
  loop and checking the seam.

## Face2 trial 2026-12-19 (mouth placement + iris + opt-in; shipped v1.6.1, board check owed)

Adversarial review of face1 found the voice stamps unsafe for
untested characters: mouth stamp trusted the landmark (Bangboo
scarf black box, Huger clothing, Totoro parked landmark = no
mouth), eye stamps trusted the C_IRIS palette slot (Ju Fufu bright
green), Ellen listening read as asleep, speaking mouth jittered.
Face2 fixes, stacked on maint1:

- **Opt-in capability (Lin):** voice eye/mouth stamps run only for
  characters that explicitly declare them — built-in rig data
  `.face1_flags` (bit0 eyes, bit1 mouth) or skippable `.mchar`
  FACE1 TLV 0x8002 (ver/flags/eye_role/reserved; old firmware
  skips it). Absent declaration = legacy: baked face in voice
  modes, blink/happy/X only. Never inferred from age/version.
  Old characters migrate one by one after five-state validation;
  new characters default to declaring (skill rule + exporter
  validation). Built-ins declared: Mapupu/Girl/Ana eyes+mouth,
  Sketchy eyes-only (baked grin). Bangboo/Totoro/Huger `.mchar`
  remain legacy until re-exported with a declaration.
- **Mouth resolver:** stamp placement comes from baked
  C_MOUTH/C_TONGUE pixels in M_FACE below the eye line between the
  eyes; landmark fallback only if it lands inside the face mask on
  skin/mouth with a mostly-face neighbourhood; otherwise no stamp
  (also removes the legacy happy-grin scarf patch). Exporter
  refuses a mouth declaration with no valid spot.
- **Sampled eye colour:** stamps use the darkest frequent baked
  eye role measured in the eye bbox (Ju Fufu dark bean centre, not
  bright C_IRIS green), unless a role is explicitly declared
  (`face1_eye_role`, e.g. C_IRIS when trusted). Fallback C_OUT.
- Ellen (`face_style=1`) listening opens a flattened eye; thinking
  keeps the flat bar. Speaking level attack/release smoothed,
  tongue grows in instead of threshold-popping.
- Host verification (built-ins + chibi four declared in harness +
  Bangboo/Totoro/Huger legacy .mchar, 11 chars x 8 states):
  census 0 everywhere, rest byte-identical vs face1 for all 11,
  legacy voice states pixel-identical to rest. Board check owed:
  voice faces + speaking smoothing on device, legacy SD character
  unchanged, migrated SD character stamps correctly.

## Face3 trial 2026-12-19 (Bangboo ring-eye happy + bean Ju Fufu; shipped v1.6.1, board check owed)

Lin: Bangboo happy still showed the yellow eye circles with an arc
inside; bean-eye Ju Fufu had never actually been rendered through
the face states (face2 harness used the old big-eye data). Root
cause: `baked_eye_geom` rejected any iris bbox with span >= 12 as
"not an eye", and Bangboo's baked eye is a 15x15 iris-role ring
around a dark centre, so happy/blink/X fell back to a small centre
patch that left the ring standing. Fix is a general engine rule,
not a `face_style` declaration, so legacy Bangboo is fixed by
firmware alone (no migrated `.mchar` re-push) and the face1 opt-in
model is unchanged:

- **Large hollow/ring eye:** when the iris bbox span is >= 12, a
  connected iris-role component (M_FACE, 8-connected) is accepted
  as the eye only if it is 13-18px in both dims, roughly square,
  >= 40px, with centroid within 3.5px of the eye landmark. The
  patch then covers the whole ring. Tall big eyes (Ju Fufu big-eye
  15x21) and off-centre/disconnected iris-coloured fringe or
  ornaments stay on the old fallback. Lid-bar expansion is skipped
  for large ring eyes (the hood outline above the ring is inside
  the x span and is not a lid).
- **Stamp colour floor:** for large eyes (patch hw > 6.5) a known
  eye role must be at least 1/4 as frequent as the dominant known
  role, so a few dark hood-outline pixels in the widened counting
  box cannot beat the bright iris (Bangboo yellow) on luminance
  and stamp an invisible dark arc. Normal eyes keep face2 sampled
  colour behaviour byte-identical.
- Happy/blink arc width clamp 10 -> 12 with a deeper arch/curve
  above width 10 (a 12px stamp at the old curvature read as a flat
  dash); error/soul X gains a 9x9 pattern for span >= 13. Both
  only affect large-eye geometry.
- **Bean-eye Ju Fufu** (v12bean, eyes 116/140,86, big-mouth
  exception retained, bean drawn in C_OUT while C_IRIS stays green)
  rendered declared-sim through rest/listening/thinking/speaking
  lo-mid-hi/error/happy/blink beside the old big-eye row: bean
  stamps land in the dark bean colour, big-eye stamps remain
  inside the green eyes (comparison only, not a candidate).
- Host verification (built-ins + chibi four with both Ju Fufu
  variants declared in harness + Bangboo/Totoro/Huger legacy
  .mchar, 12 chars x 9 states incl. blink): census 0 everywhere
  (108/108), rest byte-identical vs face2 for all 12, legacy
  listening/thinking/speaking pixel-identical to rest and to
  face2; the only changed frames vs face2 are Bangboo
  happy/blink/error (ring erased, yellow arc/curve/X only).
  Blink during voice modes uses the same geometry, so a legacy
  ring-eye character now blinks cleanly instead of fragmenting;
  non-blink voice frames are unchanged. Board check owed:
  Bangboo happy/blink/error on device with the existing legacy
  .mchar (no re-push), bean Ju Fufu still needs export +
  declaration before it can ship as an SD character.

## Face4 trial 2026-12-19 (Ana squint-smile 咪咪笑眼 only; shipped v1.6.1, board check owed)

Lin compared original v1.6.0 vs face3 Ana and preferred the original
squinting smile eyes; of previews A (face3) / B (squint) / C
(hybrid) he picked B, then narrowed scope: he has only verified
Ana, so B is implemented for Ana only, other characters migrate
one by one. Mechanism is an Ana-specific declaration,
`face_style = 2` in char_ana.c (0 = arc, 1 = Ellen flat-bar,
2 = thin squint-smile); no declared-character default change.
The `.mchar` FACE TLV still only accepts face_style 0/1, so SD
characters cannot declare 2 until that path (parser + exporter +
five-state validation) is deliberately opened per character.

- Listening (face 3): thin single-stroke squint arc (stamp kind 3,
  width capped 6, echoing the original 4x2 hollow HAPEYE) instead
  of the wide ellipse eye; o mouth unchanged.
- Thinking (face 4): half-squint bean eye (open scale 0.55 vs
  0.85), gaze + asymmetric brow + hmm mouth unchanged.
- Happy/wave (face 1): thin squint arc instead of the solid arc.
- Speaking bean eyes + talking mouth, error X, blink, rest:
  unchanged.
- Ellen flat-bar exception, Bangboo large-ring arc (face3),
  Sketchy eyes-only and legacy opt-in are untouched by
  construction (style-2 branches only).
- Host verification (12 chars x 9 states, same harness/set as
  face3): census 0 everywhere (108/108); vs face3 the only
  changed frames are Ana listening/thinking/happy -- Mapupu,
  Girl, Sketchy, chibi four (both Ju Fufu variants, Ellen),
  Bangboo/Totoro/Huger legacy are byte-identical in all 9
  states, legacy voice states still pixel-identical to rest, Ana
  rest/speaking/error/blink identical. Ana animation frames match
  preview B byte-for-byte (142/142). Board check owed: Ana
  listening/thinking/happy/wave on device; semantic note --
  listening squint reads happy/content more than attentive
  (Lin accepted this trade-off for Ana).

## Night1 trial 2026-12-20 (B2 squint canonical + Ana/Girl; shipped v1.6.1, board check owed)

Lin verified Little Girl B2, then Ana B2, and directed B2 as the
default: the shallower B1 arc was barely used, so there is no
separate B1 style. `face_style = 2` now always means the B2
geometry -- thin single-stroke squint arc, width capped 6, arch
depth matching the original happy arc (6x3, arch 2px; stamp kind 3
formula `y = cy + 0.5 - arc * 2.2`). Ana and Little Girl declare
`face_style = 2`; listening/happy/wave use the squint arc,
thinking half-squint bean + gaze/brow, speaking bean + talking
mouth, error X, rest unchanged. Future characters that declare a
squint-smile style get B2 by construction (see character skill);
declaring it is still opt-in per character after five-state
validation, and the `.mchar` FACE TLV still only accepts 0/1, so
SD characters cannot declare 2 until that path is opened per
character. Chubby and Sketchy keep their current face3 behaviour
(Lin: fine as-is); Ellen flat-bar, Bangboo ring-arc, Sketchy
eyes-only and legacy undeclared characters are unchanged.

## Tests

| Invariant | Test |
|---|---|
| I1, I2, I7 | Process: skill review loop with frame evidence + likeness scorecard in the PR (see CONTRIBUTING §5). |
| I4, R1 | `python3 characters/check_character.py characters/<name>` — files, demo format, fresh census, rest identity, motion vs control. |
| I3 | Motion metric `engine/motion_quality.py` via check script (notch_deep/toggle/flicker within 2× control); pose sweep in build workspace — GAP: ship sweep harness in repo. |
| I5, I6 | Review checklist; GAP: CI check for generated-file headers / versioned preview names. |
| R3 | Cycle render + in-video census in build workspace; GAP: ship cycle census command. HARDWARE-GATED: frame time/smoothness on device under Wi-Fi/radio load. |

## Engine fix trial 2026-12-19 (shipped v1.6.1, board check owed)

Per the Rig v2 audit (`chars-20261219/chibi-four-1367/v2-audit/`):
face overlays now size from measured baked geometry (eye iris/dark
bbox + lid bar, mouth/tongue bbox; superellipse patch, stamps scaled
to eye/mouth width, supersampled) instead of fixed Mapupu-sized
patches — blink no longer fragments big/bean eyes (built-in Ana/Girl
included), grin covers 11-15px baked mouths, happy arc scales to the
eye. `face_style=1` (rig data or skippable `.mchar` FACE TLV
0x8001, old firmware ignores it) keeps a flat-bar deadpan happy.
Tall captures: dy/squash excursion is capped by rest-top headroom
and the whole figure shifts down ≤8px when rotation would lift
ears/ahoge past ry5, so dance peaks no longer clip at the stage top
(Home canvas contact at peak remains, matching Ana). Enclosed-hole
gapfill cap 40→72px (bbox ≤14), per-cell nearest-border colour
above 40px, M_PROP passable in the gapfill flood to match census.
Host verification (built-ins + four chibi, fresh harness): census
worst 0 across all 8 dance moves + demo + squash sweep for every
character; chibi dance miny ≥5 (was 0). Jump height for tall
characters is visibly reduced at peak — owner decision if that
trade is wrong. Board check owed before any release claim.

## Face engine hybrid D phase 1 trial 2026-12-19 (shipped v1.6.1, board check owed)

Parametric face on Rig2/SD (previously idle-only baked smile in every
voice mode): `pose2_t` gains appended zero-neutral params
(`mouth_open`, `gaze_x/y`, `eye_open_delta`, `brow`, `blush`,
`face_seed`; all-zero = rest byte-identical, no patch) and face
presets 3 listening (wide eyes + o mouth), 4 thinking (narrower
eyes, gaze offset, asymmetric brow, hmm mouth), 5 speaking (baked
eyes, mouth height from audio level, blush), 6 error (X + flat
mouth); 0 rest / 1 happy / 2 soul unchanged. Template voice modes
drive the presets, speaking `mouth_open` from level. Blink is no
longer a 3.7 s metronome: seeded per character name (or
`face_seed` per instance) epoch hash, start offset 0.8-2.8 s per
3.7 s epoch, deterministic in t. `face_style=1` (Ellen) keeps the
flat bar in listening/thinking. Parked mouth landmarks above the
eye line (Sketchy forehead) never get a mouth stamp, so Sketchy
keeps its baked grin in voice modes. Host harness (built-ins +
four chibi): census 0 for every character x rest/listening/
thinking/speaking lo-mid-hi/error/happy; 17 blinks/60 s each with
per-character phase. Phase 2 (emotion API, sad/surprised/sleepy/
love) and phase 3 (authored .mchar overrides) not implemented.
Board check owed: voice-mode faces on device, speaking mouth vs
level, blink desync in alarm party.

## KEYS2B-gentle + spiral error face (beta.14, board check owed)

**KEYS2B-gentle** replaces the shared idle-cycle key table
(`KEYS2` in `rig_cycle_engine.c`) with a denser, gentler
choreography: intermediate anticipation/approach/micro-press/
recover keys around bow, lean, hinge/grab, rise, catch, wave
and stretch, reduced peak amplitudes (e.g. hip hinge
-1.00 -> -0.36 sink with arm swing -1.15), breathing keys at
rest, and `rigid_sway` now interpolated between keys like
every other pose field (rigid ear/tail bones, 0x8004, follow
the sway instead of stepping). Motivation: the old sparse
keys made appendage roots and outlines flicker between poses
on sticker/native characters. Host flicker metric for the
gentle table: **1.241, gate <= 1.25** (host simulation only;
device flicker/frame time still board-owed). Compatibility
rule (Lin, 2026-12-22): any engine/system update must not
break old logic — old `.mchar` files render through the same
table with no format change, rest pose is unchanged
(all-zero key at t=0 and at the 14.0 s loop seam), and
characters without rigid bones keep the legacy figure.
Regression evidence required before publish: old SD
characters render unchanged apart from the gentler idle
motion, census still 0, rest identity intact.

**Spiral error face (Ana, opt-in)** — new skippable `.mchar`
TLV `MCHAR_SEC_FACE_ERROR_STYLE = 0x8005` (ver u8 = 1,
style u8: 0 legacy X, 1 spiral B, reserved u16 = 0).
Built-in Ana declares `face_error_style =
FACE_ERROR_SPIRAL_B`; SD characters opt in via the TLV.
Error state (face 6) only, and only when the character also
declares voice eyes+mouth (`face1_flags`): spiral ring eyes
sized from measured baked-eye geometry with an orbiting core
(opposite phase per eye, 1.2 s period, deterministic in t),
brows lowered 1 px, wavy mouth (mouth stamp kind 4) — all
stamped in head-local coordinates through the B_HEAD bone
matrix, so they inherit head rotation/translation exactly
like the legacy X stamp, never a screen-space overlay.
Fail-closed: absent TLV, style 0, unknown version/style, or
undeclared eyes/mouth all resolve to the exact legacy X-eye
error and never reject the character; duplicate TLV or
nonzero reserved rejects (structural). Old firmware skips
0x8005 and renders legacy X. Soul (face 2) and every other
character/state are untouched. Opt-in validation must
confirm the brow band is plain face fill for that character
before declaring spiral. Board check owed: Ana error face on
device (orbit smoothness, brow band, head-motion tracking),
plus an old `.mchar` without 0x8005 rendering legacy X
unchanged.
