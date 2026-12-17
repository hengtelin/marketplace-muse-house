# Manifest — muse-character-repo

Every file in the repo and what it is for. Generated files say so;
never hand-edit them.

- `MANIFEST.md` — This file list.
- `README.md` — Start here — prerequisites, phase flow, hard gates, token rule, card/build steps.
- `cycle/README.md` — Cycle template: template vs character, Rig2 renderer, add-character steps, gates.
- `cycle/anim_template.c` — Host cycle renderer harness (sdf|rig2).
- `cycle/apply_template.py` — Provenance: how template hooks were derived (original not in repo; do not re-run).
- `cycle/char_ana_cycle.c` — Ana cycle data.
- `cycle/char_girl_cycle.c` — Girl cycle data.
- `cycle/char_mapupu_cycle.c` — Mapupu cycle data (palette, minis, floor item).
- `cycle/cycle_char.h` — Cycle character interface (palette rules, flags, minis, floor item).
- `cycle/include/muse_pixel.h` — 128x80 stage renderer API header (template side).
- `cycle/include/muse_state.h` — Mode/state types (template copy).
- `cycle/make_rig_cycle_engine.py` — Regenerates rig_cycle_engine.c from engine/rig_engine.c (repo-runnable).
- `cycle/muse_pixel_template.c` — 238.4 s idle-cycle renderer (SDF + Rig2 composite); regression-gated.
- `cycle/render_cycle.py` — Build + render full cycle MP4 (needs ffmpeg; ~2.8 GB scratch).
- `cycle/rig_cycle.c` — Pose synthesis + palette remap + 2:1 composite glue.
- `cycle/rig_cycle.h` — Rig2-in-cycle entry points / anchors interface.
- `cycle/rig_cycle_engine.c` — Generated engine copy for the cycle — do not hand-edit.
- `firmware/FIRMWARE-INTEGRATION.md` — Registry/card steps + SDK-side pieces you must implement (SDK overlay included in `firmware/sdk-overlay/`).
- `firmware/SD-TOKEN-HOWTO.md` — Owner-facing token.txt/wifi.txt + first-boot setup how-to.
- `firmware/port_avatar.py` — Regenerates SDK avatar component files from repo host sources.
- `engine/README.md` — Engine overview, sample characters, build/render + verification record.
- `engine/anim_generic.c` — Host demo renderer harness (14 s timeline -> PPM frames).
- `engine/census_check.c` — Interior-hole census over the demo loop; fresh-compile before trusting.
- `engine/char_ana.c` — Ana Bear sample character data (same frame as girl).
- `engine/char_girl.c` — Little Girl sample / slim standard-frame data.
- `engine/char_mapupu.c` — Chubby standard-frame character data (Mapupu artwork — see README flag).
- `engine/chars/ana/landmarks.json` — Ana measured landmarks.
- `engine/chars/ana/rest_preview.png` (omitted from the initial GitHub import; regenerable via the make/render scripts) — Ana rest preview image.
- `engine/chars/ana/rest_shape.h` — Ana rest capture (indices+mask).
- `engine/chars/girl/landmarks.json` — Girl measured landmarks.
- `engine/chars/girl/rest_preview.png` (omitted from the initial GitHub import; regenerable via the make/render scripts) — Girl rest preview image.
- `engine/chars/girl/rest_shape.h` — Girl rest capture (indices+mask).
- `engine/chars/mapupu/rest_shape.h` — Mapupu rest capture (indices+mask) — standard frame.
- `engine/make_ana.py` — Draws Ana rest capture -> chars/ana/rest_shape.h + landmarks.
- `engine/make_engine.py` — Regenerates rig_engine.c from original Rig2 source (not in repo; shipped engine is current).
- `engine/make_girl.py` — Draws girl rest capture -> chars/girl/rest_shape.h + landmarks.
- `engine/motion_quality.py` — Motion-quality metric (notch/tear, outline continuity, flicker) vs control.
- `engine/muse_pixel.h` — 256x160 stage renderer API header (rig side).
- `engine/muse_state.h` — Mode/state types shared with the SDK.
- `engine/render_generic.py` — Render a character demo GIF from repo files only.
- `engine/rig.h` — Character data contract (rig_char_t, palette roles, mask parts).
- `engine/rig_engine.c` — Generated generic warp engine — do not hand-edit.
- `samples/previews_ana_v4.gif` (omitted from the initial GitHub import; regenerable via the make/render scripts) — Reference demo GIF (Ana v4, 350 frames, 512x320).
- `skill/character_creation/SKILL.md` — Executable character-creation process (phases 1-7, reviewer loop, lessons).
- `skill/character_creation/skill.yaml` — Skill metadata for installing the skill.

## Added for the shared repo (2026-12-09)

- `engine/char_sketchy.c`, `engine/make_sketchy.py`,
  `engine/chars/sketchy/` — Sketchy Mapupu (Chubby frame, marker-sketch
  style; sprout length = ear length), approved sample character.
- `cycle/char_sketchy_cycle.c` — Sketchy in the 238.4 s cycle (marker
  prop fires ink sparkles in the Slug scene).
- `samples/previews_sketchy_v29.gif` (omitted from the initial GitHub import; regenerable via the make/render scripts) — approved Sketchy demo.
- `firmware/sdk-overlay/` — full SDK-side change set as an overlay
  tree (see `firmware/FIRMWARE-INTEGRATION.md`); base commit recorded
  in `firmware/sdk-overlay/BASE_COMMIT.txt`.

## Character contributions

- `CONTRIBUTING.md` — How to submit a character: frame choice,
  submission folder contract, gates, PR review criteria, NVS
  append-only rule.
- `characters/README.md` — Contributed-character folder index.
- `characters/_template/` — Submission template (brief + registry
  snippet + file checklist).
- `characters/check_character.py` — Mechanical submission gates
  (files, demo, fresh census, rest identity, motion vs control).
- `characters/manifest.json` — Shipped characters, frame, author,
  NVS value, status; next free NVS value.

## SD-loaded characters

- `firmware/sd-characters/README.md` — `.mchar` v1 format spec + use
  (drop in `/characters/`, filename stem = id, caps 8 loaded / 64
  examined, reboot, double-tap to choose, missing-card fallback).
- `firmware/sd-characters/export_mchar.py` — exporter from a
  contributed package (never compiles contributed C).
- `firmware/sd-characters/sketchy_sd.mchar` (omitted from the GitHub
  import; regenerable with the exporter) — sample SD character
  (3,937 B, id `sketchy_sd`; built-in id `sketchy` is reserved).
- `firmware/sd-characters/mchar.h` / `mchar.c` — reference parser,
  shared with the firmware.
- `firmware/sd-characters/character_tap.h` / `character_tap.c` —
  double-tap gesture state machine, shared with the firmware.
- `firmware/sdk-overlay/esp32/components/muse/muse_sd_character.*`,
  `muse_sd_cycle.c`, `muse_sd_rig.c` — SD character loading in the
  firmware overlay.
- `firmware/sdk-overlay/esp32/components/muse/muse_app.c`,
  `muse_audio.c` / `muse_audio.h` — boot ordering (display first,
  audio heap fix) and audio availability/degradation.

## Design docs

- `docs/design/README.md` — design-doc index, shape, push checklist.
- `docs/design/*.md` — one doc per component (apps, clock/timer,
  hotspot file transfer, batch flashing, OTA, SD backgrounds,
  Taiko packs, wizard, Wi-Fi, token/pairing, character
  engine/transfer/server, radio/SD music, boot/memory, P4 board,
  Rig v2 beta); see the index for status per doc.
- `docs/DEPLOY-CUSTOM-CHARACTERS.md` — three ways to deploy a
  customized character.
