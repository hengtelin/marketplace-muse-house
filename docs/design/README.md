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

## Harness docs (for the user's Muse)

Three dev-only harness docs tell a developer's Muse how to
work in this repo. They are documentation only — not compiled
into firmware, not embedded in any `.bin`, not shipped to the
gadget. They own development/evaluation process only; runtime
contracts (sandbox, host_api, file formats, OTA behaviour)
are system design and live in the component docs below, each
with `min_firmware` and published/bench status. Start from
the one matching the task, then follow its links into the
component docs:

- [firmware-eval-harness.md](firmware-eval-harness.md) —
  evaluating a firmware build: layered evidence (host → QEMU →
  sim → board HIL), fixed suite, floors, build-bound evidence.
  No LLM judge; an advisory reviewer only.
- [avatar-dev-harness.md](avatar-dev-harness.md) — making or
  reviewing a character: references, A/B variants, real-render
  previews routed by target version, three judges, junction
  checks, owner verdict, pool handoff.
- [game-dev-harness.md](game-dev-harness.md) — making or
  reviewing a Lua game/app: sim-first entry plans,
  three-evidence board proof, simulated-player and expert
  judges kept separate, owner playtest, Store handoff.
- [simulation-system.md](simulation-system.md) — full-stack
  simulation system: production code, leaf shims, deterministic
  same-plan sim-to-HIL evidence, independent sim versioning.
- [defect-ledger.md](defect-ledger.md) — shared ledger the
  three harnesses' improvement loops write to.

Approved by Lin 2027-01-01.

## Components

| Doc | Component | Status |
|---|---|---|
| [boot-and-memory.md](boot-and-memory.md) | Boot order, splash, audio degradation, RAM budget | Verified 2026-12-09; PSRAM opt shipped v1.6.0, board check owed |
| [wifi-setup.md](wifi-setup.md) | Hotspot QR, welcome page, wifi.txt, join termination | Shipped v1.5; popup-once/token/Wi-Fi board checks owed |
| [hotspot-file-transfer.md](hotspot-file-transfer.md) | Hotspot welcome page, .mchar/.mp3/Taiko-zip upload to SD | Shipped v1.5; Wi-Fi transfer test passed 2026-12-16 |
| [token-and-pairing.md](token-and-pairing.md) | SDK token sources, pairing, reset semantics | SD + setup-page import shipped; real pairing hardware-gated |
| [character-engine.md](character-engine.md) | Rig2 engine, frames, likeness/motion gates | Verified host-side; frame time hardware-gated |
| [sd-characters.md](sd-characters.md) | `.mchar` loading, double-tap selection | Built + host-tested; device check pending |
| [sd-backgrounds.md](sd-backgrounds.md) | Home backgrounds (built-ins + SD packs), append/replace actions, picker UX | Shipped v1.5; remote/hotspot push + dance actions v1.6.0, board check owed; double-tap picker v1.6.1, board check owed |
| [character-transfer.md](character-transfer.md) | Phone → device character transfer (hotspot/LAN upload) | Built; shipped as hotspot File Transfer in v1.5 |
| [radio-and-sd-music.md](radio-and-sd-music.md) | Internet radio, SD MP3 playback | Built; smoothness hardware-gated, known gap |
| [character-server.md](character-server.md) | Private character distribution server (Muse → gadget via Cloudflare) | Backend live (trial); character-service UI not in v1.5 BIN |
| [unit-control-push.md](unit-control-push.md) | Muse Wi-Fi push: file.put_url .mchar/background, unit config/alarm/timer, server autopair | Shipped v1.5.2, live-verified 2026-12-18; background/alarm v1.6.0 board check owed |
| [versioning.md](versioning.md) | Firmware version numbers: major/minor/patch, trials, release rules | Adopted 2026-12-20; v1.6.1 patch example |
| [test-suite.md](test-suite.md) | Fixed per-release regression suite, publish gate | Approved 2026-12-31; every major beta runs whole suite |
| [firmware-eval-harness.md](firmware-eval-harness.md) | Firmware eval harness for a developer's Muse (dev-only, not in bin) | Approved by Lin 2027-01-01 |
| [avatar-dev-harness.md](avatar-dev-harness.md) | Avatar dev harness for a developer's Muse (dev-only, not in bin) | Approved by Lin 2027-01-01 |
| [game-dev-harness.md](game-dev-harness.md) | Game dev harness for a developer's Muse (dev-only, not in bin) | Approved by Lin 2027-01-01 |
| [fullstack-sim.md](fullstack-sim.md) | Tier 1 full-stack simulator: production shell on host, same HIL plan sim-first | Built 2026-12-31; 29/29 acceptance oracles pass, board HIL still required |
| [simulation-system.md](simulation-system.md) | Simulation system design: production code + leaf shims, deterministic same-plan sim→HIL, bad-script interception, bound evidence, independent sim versioning (dev-only, not in bin) | Approved by Lin 2027-01-01 |
| [ota-update.md](ota-update.md) | GitHub-release OTA (Settings → Software update) | Shipped; v1.6.1 Latest 2026-12-20, OTA from v1.2+, streaming check + release self-check gate |
| [batch-flashing.md](batch-flashing.md) | Queue batch-flash pipeline for many boards | Delivered 2026-12-16; first Windows run pending |
| [p4-board.md](p4-board.md) | Guition JC4880P443 ESP32-P4+C6 board target | Spike built 2026-12-13; hardware-gated |
| [apps.md](apps.md) | Apps grid/framework, Radio/Mario/Raiden/Taiko/Flappy/Clock, idle autopilot | Shipped v1.5; danmaku/side-hop v1.5.2, shared framebuffer v1.6.0, board pass pending; 5-tile pager v1.6.1, board check owed |
| [voice-actions.md](voice-actions.md) | Voice-request routing (skill + device.guide), timer/alarm labels, capability roadmap | Skill live; guide/labels v1.6.2-beta.2 beta prerelease, board check owed |
| [addons.md](addons.md) | Add-ons: gadget-downloaded SD packs (phase 1: English voice pack), pinned trust, install/OTA exclusion | Shipped v1.6.2-beta.15 beta prerelease 2026-12-23; board checks owed |
| [clock-and-timer.md](clock-and-timer.md) | Resident Clock page, Timer/Alarm/Setting menu, NTP/TZ/manual, ring auto-open/party, guest cameos | Shipped v1.5; alarm/party v1.6.0, board checks owed; resident Clock page v1.6.1, board check owed |
| [rig-v2-beta.md](rig-v2-beta.md) | Rig framework v2 beta: held props + squash, v1 stable default | In firmware as beta opt-in; board pass pending |
| [taiko-song-packs.md](taiko-song-packs.md) | Taiko SD song packs: format, loader, generic stage | Shipped; 3-2-1 wider windows v1.4; offset calibration owed |
| [ui-and-wizard.md](ui-and-wizard.md) | Pager tiles, first-boot wizard + Ana introduction, BOOT, touch, ghost2, wave-first | Shipped v1.5; ghost2/wave v1.5.2, board checks owed; Clock\|Home\|Apps\|Music\|Settings pager v1.6.1, board check owed |

## How to update

- A behaviour change updates its component doc **in the same
  work**, and the docs are pushed together with the change
  **before release** (Lin, 2026-12-19: every functional change
  synchronously updates the design doc, so changes keep meeting
  the design requirements). Requirements/invariants are numbered;
  never renumber — append, and mark superseded items as such.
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
