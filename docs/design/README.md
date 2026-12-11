# Design docs

One doc per key component. Each doc has the same shape:

1. **Requirements** (R1, R2, …) — key features that must be fulfilled.
2. **Invariants** (I1, I2, …) — key bugs to avoid, each with its
   incident origin where it came from a real failure.
3. **Tests** — every invariant links to an internal unit/simulation
   test (exact file + command), or is marked **HARDWARE-GATED**
   with the exact board check, or **GAP** with the proposed test.
   No fake coverage: a source-contract test is labelled as such and
   does not claim hardware behaviour.

## Components

| Doc | Component | Status |
|---|---|---|
| [boot-and-memory.md](boot-and-memory.md) | Boot order, splash, audio degradation, RAM budget | Verified on hardware 2026-12-09 (Step 0d) |
| [wifi-setup.md](wifi-setup.md) | Hotspot QR, setup page, wifi.txt, join termination | Hotspot verified; Joining termination + token entry = Step 1, pending hardware gate |
| [token-and-pairing.md](token-and-pairing.md) | SDK token sources, pairing, reset semantics | SD import built; real pairing hardware-gated |
| [character-engine.md](character-engine.md) | Rig2 engine, frames, likeness/motion gates | Verified host-side; frame time hardware-gated |
| [sd-characters.md](sd-characters.md) | `.mchar` loading, double-tap selection | Built + host-tested; device check pending |
| [radio-and-sd-music.md](radio-and-sd-music.md) | Internet radio, SD MP3 playback | Built; smoothness hardware-gated, known gap |
| [ui-and-wizard.md](ui-and-wizard.md) | Tabs, first-boot wizard, BOOT, touch | Wizard verified in Step 0d gate; details hardware-gated |

## How to update

- A behaviour change updates its component doc **in the same
  commit**. Requirements/invariants are numbered; never renumber —
  append, and mark superseded items as such.
- A new invariant needs a test link or an explicit HARDWARE-GATED /
  GAP entry in the same commit. A bug fix adds the invariant that
  would have caught it, with the incident as origin.
- When a GAP test lands, replace the GAP with the exact command.

## Push checklist

Before pushing to git:

- [ ] Design docs updated for every behaviour change in the push.
- [ ] New/changed invariants have test links or hardware gates.
- [ ] Linked tests actually run; output or hardware result noted.
- [ ] Status lines still truthful (verified vs pending vs gated).
- [ ] Secrets scan clean: no tokens, no `token.txt`/`wifi.txt`,
      no `.bin`, no personal names/paths.
- [ ] Distinct versioned names for any preview/firmware file.
