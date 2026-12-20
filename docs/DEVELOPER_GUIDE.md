# Developer guide

How to build, test, review, and release Marketplace House firmware
and characters. This guide is the workflow contract for
contributors — humans and their coding agents (Muses) alike.

Related docs, read the one that matches your change:

- [`../CONTRIBUTING.md`](../CONTRIBUTING.md) — contributing a
  character (submission contract).
- [`design/README.md`](design/README.md) — per-component design
  docs: requirements, invariants, and their tests.
- [`design/versioning.md`](design/versioning.md) — version numbers,
  trials, beta channel, release rules.
- [`../HARDWARE.md`](../HARDWARE.md) — board, pin map, memory
  budget, flashing, quirks.
- [`../firmware/FIRMWARE-INTEGRATION.md`](../firmware/FIRMWARE-INTEGRATION.md)
  — how the SDK overlay is wired into a firmware build.
- [`../skill/marketplace_muse_house/SKILL.md`](../skill/marketplace_muse_house/SKILL.md)
  — the public skill that teaches a user's Muse to operate the
  gadget (voice routing, updates, flashing, troubleshooting).
  Keep it in sync when commands or routing rules change.

The short version of the whole workflow:

1. Work on a branch / trial build, never directly on a release.
2. Update the component design doc in the same change.
3. Simulate on the host and look at the actual rendered UI.
4. Get an independent reviewer (subagent or human) to check it.
5. Check memory/performance against the previous release.
6. Run the OTA self-check before anything is published.
7. Ship to the **beta channel first**, test on your own device,
   then promote to stable. Never the other way round.

## Setup

You need:

- An FNK0104B / ES3C28P-class board (ESP32-S3, 16 MB flash,
  8 MB PSRAM, 320×240 ILI9341 display, FT6336G capacitive touch)
  if you want to verify on hardware. Board details:
  [`../HARDWARE.md`](../HARDWARE.md).
- Your own checkout of the public `muse-gadget-sdk` and an
  ESP-IDF install that builds it (the reference builds used
  ESP-IDF v6.0.1). This repo's firmware is an overlay on that
  SDK: `firmware/sdk-overlay/` is copied over the SDK tree.
- Host tools for simulation and gates: a C compiler (`cc`),
  Python 3 with Pillow and numpy, and ffmpeg for video previews.
- `esptool` (`python -m esptool`) for USB flashing.

Character-only contributors do not need ESP-IDF: flash the
prebuilt tokenless firmware once and iterate with `.mchar` files
on microSD. See
[`DEPLOY-CUSTOM-CHARACTERS.md`](DEPLOY-CUSTOM-CHARACTERS.md).

## Build

Apply the overlay to your SDK checkout, port the character data,
then build with the SDK's board command:

```
rsync -a firmware/sdk-overlay/esp32/ <your-sdk>/esp32/
MUSE_GADGET_SDK=<your-sdk> python3 firmware/port_avatar.py
# in your SDK checkout:
tools/muse/board.sh build es3c28p
```

Builds are **tokenless, always** (see "Security" below). Verify
three ways before sharing any binary:

1. The token config is empty (`CONFIG_GADGET_SDK_TOKEN=""`).
2. The build prints the expected "No SDK token" warning.
3. The token prefix string occurs zero times in the binary.

Every preview and firmware file gets a **distinct versioned
name**, reported with byte size and SHA256. Reused names have
flashed old builds and shown cached renders; treat a reused name
as a bug.

## Flash

Check the board's serial port every time — it changes when boards
are replugged. Two ways to write firmware over USB:

- **Segmented flash (normal update, preserves setup).** Four
  files at fixed offsets — bootloader `0x0`, partition table
  `0x10000`, OTA data `0x1d000`, app `0x20000`. These segments
  skip the NVS partition (`0x11000`–`0x1d000`, where Wi-Fi,
  token, pairing, and settings live), so nothing is erased:

  ```
  python -m esptool --chip esp32s3 -p COM4 -b 460800 --before default-reset --after hard-reset write-flash 0x0 <name>-bootloader.bin 0x10000 <name>-partition-table.bin 0x1d000 <name>-ota-data.bin 0x20000 <name>-ota.bin
  ```

  Replace `COM4` with your board's actual port. Every firmware
  delivery message includes this ready-to-paste command; nobody
  should have to ask for it.
- **Merged image at `0x0` (first flash / recovery only).** A
  merged image spans NVS and **erases Wi-Fi, token, pairing, and
  settings**. Same for `erase-flash`. Never use either for a
  routine update.

OTA from GitHub (Settings → Software update) also preserves
setup and writes only the inactive app slot. OTA works from
v1.2 onward; v1.1 or older needs one USB flash first. After an
OTA reboot, leave the gadget alone for about two minutes while
the new image passes its rollback health gate — power-cycling
early can roll it back by design. Details:
[`design/ota-update.md`](design/ota-update.md).

## Architecture pointers

- `firmware/sdk-overlay/esp32/components/muse/` — the gadget
  firmware: UI pager (Clock | Home | Apps | Music | Settings),
  voice push-to-talk, apps/games, settings, OTA, hotspot setup,
  SD import. Voice-request routing (device.guide, timer/alarm
  labels, snooze, capability roadmap):
  [`design/voice-actions.md`](design/voice-actions.md).
  Start from the component's design doc in
  [`design/`](design/README.md), not from the code alone.
- `engine/` + `cycle/` — the Rig2 character engine and the
  ~238 s idle-cycle template. Character process:
  `skill/character_creation/SKILL.md`.
- `characters/` — contributed characters, template, gates,
  manifest. NVS character values are append-only, never reused
  or reordered.
- `firmware/sd-characters/` — `.mchar` SD character format and
  exporter; SD backgrounds and Taiko packs have their own design
  docs ([`design/sd-backgrounds.md`](design/sd-backgrounds.md),
  [`design/taiko-song-packs.md`](design/taiko-song-packs.md)).
- Core/app separation: apps are installed modules shown only
  when present, with a visible Exit; core firmware does not
  hard-depend on any app.

## Contribution workflow

### Branches and trials

- One feature or fix per branch/PR. Keep unrelated changes out;
  a reviewer must be able to see exactly what the change does.
- Trial builds are named `<feature>N` (`night1`, `face4`,
  `bubble2`) stacked on the current release and keep the **base
  embedded version** — a trial never claims a version it has not
  earned. Trials are handed over as a segmented zip directly and
  are never published as Latest. Full rules:
  [`design/versioning.md`](design/versioning.md).
- When several trial packages exist, name the single current one
  to flash and say plainly that earlier ones are superseded.

### Design docs move with the code

Every functional change updates its component design doc **in
the same commit**, and docs are pushed together with the change,
before any release. Requirements and invariants are numbered;
never renumber — append, and mark superseded items as such.

- A new invariant needs a linked unit/simulation test, or an
  explicit **HARDWARE-GATED** check / **GAP** with a proposed
  test. No fake coverage: a source-contract test is labelled as
  such and does not claim hardware behaviour.
- A bug fix adds the invariant that would have caught it, with
  the incident as its origin.
- Status lines stay truthful: verified vs board-pending vs
  gated. A feature in the source tree is not a feature in the
  shipped build — check the delivered binary.

### Simulation testing (before hardware)

Simulate first, flash second. The host can render the real UI
and character engine, and most layout/animation defects are
visible there.

- **All UI work is visualized and inspected before delivery.**
  Render the actual UI at device resolution (320×240) and look
  at it: text overflow, clipping, alignment, occlusion, labels
  covering the thing they name. A change that was not rendered
  was not verified.
- Simulate **multiple scenarios**, not one happy path: short and
  long text, English and CJK, empty/error/offline states,
  speaker-off, night mode, different characters and
  backgrounds, interruption (barge-in, alarm, sleep, swipe
  mid-flow).
- Character/animation previews are animated (GIF/MP4), not only
  contact sheets; include a contact sheet for frame-by-frame
  inspection. Verify frames from the delivered file itself.
- Run the mechanical gates that apply: character census
  (interior holes = 0), rest-identity, motion metric, host unit
  tests. A gate PASS is the floor, not the review.
- State plainly what simulation cannot prove (real screen
  tearing, touch feel, frame time under load, reboot
  persistence) and list those as board checks.

### Independent review loop

The builder does not grade their own work. Every non-trivial
change gets an independent reviewer — a fresh-context subagent
or a human who did not write it — before it ships.

- The reviewer judges from evidence (rendered frames, simulation
  output, diffs), adversarially: layout/UX, code correctness,
  and likeness for characters are separate hard gates.
- The reviewer **flags deviations; only the repo owner accepts
  them.** A PASS with unflagged deviations is invalid. Every
  delivery message lists its flagged deviations in the same
  message — never silently dropped.
- Iterate: fix, re-simulate, re-review. Character work allows
  up to five rounds; if it still has not converged, escalate to
  the owner with the remaining defect list instead of delivering
  a merely presentable version.
- Approval is scoped to what was actually validated. "Looks good
  on Ana" does not approve the same change on every character;
  migrate and validate one by one. A terse "Ok" beside open
  questions is not a go-ahead to build, publish, or push.

### Memory and performance checks

PSRAM is the scarce resource on this board; memory starvation
has broken OTA checks and file pushes in the field. Every
firmware change is compared against the previous release:

- **PSRAM free and largest free block** (device health report)
  before/after, shortly after boot and after exercising the
  changed feature. Fragmentation matters: a large total with a
  small largest block still fails big allocations.
- **Allocations on hot paths**: caption/render/input paths
  should not allocate per frame or per caption. New static
  buffers and LVGL objects are counted and justified.
- **Frame/render cost** of the changed UI, and binary size
  against the 4 MB OTA slot headroom.
- **OTA headroom**: the update check runs a streaming parser
  with a small buffer; do not reintroduce large contiguous
  allocations on the OTA path. See
  [`design/boot-and-memory.md`](design/boot-and-memory.md) and
  [`design/ota-update.md`](design/ota-update.md).
- Report the numbers in the PR. "Should be fine" is not a
  measurement.

### OTA self-check gate

Before **any** firmware version is published to GitHub — beta
included — run the OTA self-check and confirm the release will
not break updating *to* it. A broken upgrade path is
catastrophic for users who can no longer receive fixes.

The check covers, at minimum: release discovery order, version
comparison (including `vX.Y.Z-beta.N < vX.Y.Z`), stable channel
ignoring prereleases, redirect handling, HTTPS-only downloads,
digest verification, exactly one `*-ota.bin` asset, slot
headroom, rollback health gate, and the streaming check parser
under low-memory conditions. Design docs and README status are
synced and pushed before the release, never after.

### Beta first, then stable

New firmware reaches users in two steps. There is no direct
path from a trial build to stable Latest.

1. **Publish a beta prerelease** `vX.Y.Z-beta.N` (GitHub
   prerelease, never Latest) with exactly two assets: the
   `*-ota.bin` and the segmented zip, hashes in the release
   notes. Beta builds follow every release rule: tokenless, OTA
   self-check, docs synced.
2. **Test it on your own device.** Enable Settings → Software
   update → **Beta updates** on your gadget (per-device opt-in,
   stable is the default), update over OTA, and run the board
   checklist below. Stable devices never see the beta.
3. **Fix in beta** (`-beta.2`, …) until the checklist passes.
   Turning beta off never forces a downgrade; the device stays
   on its beta until a higher stable appears.
4. **Promote to stable** `vX.Y.Z` as Latest. Stable supersedes
   every beta of the same version, so beta devices update to it
   normally. Notify the group for minor and major releases;
   patch releases may be left for users to discover.
5. Confirm on a real board that the update **sticks**: new
   version shown, a later check reports up to date, and no
   rollback after waiting past the health gate plus a
   power-cycle. Do not claim OTA works from source inspection
   alone.

Version bump rules (major/minor/patch, when a refactor rides
along, direct OTA skipping versions) live in
[`design/versioning.md`](design/versioning.md). Decide the bump
before building and set it in every tree that carries the
version, so tag, embedded string, release title, and docs
status always match.

### Board test checklist (beta and stable)

- [ ] OTA from the previous stable (and from the previous beta,
      for a promotion) installs, reboots, shows the new version,
      reports up to date on re-check, survives power-cycle
      without rollback.
- [ ] Wi-Fi, token, pairing, character/background choice, and
      settings survive the update.
- [ ] The changed feature works on the real screen: touch
      targets, swipe vs tap, no ghosting/tearing regression,
      readable in night mode if applicable.
- [ ] Push-to-talk round trip: listening → thinking → speaking,
      barge-in, offline note handling.
- [ ] PSRAM free / largest block from the health report,
      compared with the previous release.
- [ ] Sleep/wake, alarm ring, and app exit still behave;
      interruptions of the new feature are safe.

## Security

- **Never commit a token.** No SDK tokens, `token.txt`,
  `wifi.txt`, personal paths/names, or `.bin` files in the repo.
  Firmware builds tokenless; each person supplies their own
  token via the setup page or `token.txt` on their microSD card
  (the card is then a credential — say so). A tokened build for
  one person's own unit needs that owner's fresh explicit
  consent for that one build.
- Run the secrets scan before pushing (`tools/check_secrets.py`)
  and keep it clean.
- Remote-control surfaces (`unit.*` commands, file push) follow
  their design docs; new ones need the same treatment as OTA:
  authenticated transport, digest checks where files move, and
  explicit owner confirmation for anything destructive.

## Pull request checklist

- [ ] Branch contains one feature/fix; trial naming if it is a
      trial, embedded version unchanged for trials.
- [ ] Component design doc updated in the same commit; new
      invariants have tests or explicit HARDWARE-GATED / GAP
      entries; status lines truthful.
- [ ] Host simulation evidence attached (rendered UI at
      320×240, animated preview for motion), inspected for
      overflow/clipping/alignment/occlusion; scenarios listed.
- [ ] Mechanical gates run; output attached.
- [ ] Independent reviewer verdict attached (rounds + final
      result); every flagged deviation listed in the PR, none
      silently accepted.
- [ ] Memory/perf numbers vs previous release: PSRAM free,
      largest block, new allocations/statics, binary size, OTA
      headroom.
- [ ] Tokenless verified three ways; secrets scan clean; no
      `.bin`, `token.txt`, or `wifi.txt` in the diff.
- [ ] Distinct versioned names for previews/binaries, with byte
      size + SHA256; flash command included for any firmware
      hand-off.
- [ ] Release path stated: beta prerelease first, own-device
      board checklist, then stable. OTA self-check result
      attached for anything that will be published.
- [ ] What is still board-pending is stated plainly.
