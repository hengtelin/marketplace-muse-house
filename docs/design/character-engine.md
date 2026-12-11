# Character engine (Rig2)

Status: verified host-side (rest identity, census, motion metric,
reviewer loop); on-device frame time hardware-gated. Process:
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

## Tests

| Invariant | Test |
|---|---|
| I1, I2, I7 | Process: skill review loop with frame evidence + likeness scorecard in the PR (see CONTRIBUTING §5). |
| I4, R1 | `python3 characters/check_character.py characters/<name>` — files, demo format, fresh census, rest identity, motion vs control. |
| I3 | Motion metric `engine/motion_quality.py` via check script (notch_deep/toggle/flicker within 2× control); pose sweep in build workspace — GAP: ship sweep harness in repo. |
| I5, I6 | Review checklist; GAP: CI check for generated-file headers / versioned preview names. |
| R3 | Cycle render + in-video census in build workspace; GAP: ship cycle census command. HARDWARE-GATED: frame time/smoothness on device under Wi-Fi/radio load. |
