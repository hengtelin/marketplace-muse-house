# Marketplace House

> **Status (2026-12-20, v1.6.1):** Latest release is
> [v1.6.1](https://github.com/hengtelin/marketplace-muse-house/releases/tag/v1.6.1)
> — PSRAM optimization, background alarm/countdown with ring
> auto-open + party, background remote push/hot-load and dance
> actions, on top of v1.5.2 (ghost2 display, wave as first Home
> action, unit control/file push, danmaku, side hop, OTA-check
> OOM fix). Board verification of the v1.6.0 combination is still
> owed; OTA one unit and confirm it sticks before group rollout.
> v1.6.1 adds: Clock | Home | Apps | Music | Settings pager
> with resident Clock page, character-engine fixes, opt-in
> voice faces (Ana/Girl B2 squint-smile), maintenance update
> mode, Settings > Display brightness + night mode
> (22:00-07:00 half brightness), and a Stable/Beta update
> channel (stable default, beta opt-in per device). Board verification owed;
> OTA one unit and confirm it sticks before group rollout.
> (all builds: [Releases](https://github.com/hengtelin/marketplace-muse-house/releases)).
> Tokenless FNK0104B / ES3C28P firmware with an Apps layer (Radio,
> Mario, Raiden 雷霆战机, Taiko, Flappy, Clock/Timer), home
> backgrounds (Classic / Seaside Day / Cozy Room / Office plus SD
> packs in `/backgrounds/`), background actions (Cozy Room appends a
> DDR action after the idle cycle; Office replaces the cycle with
> only effortless / sweating / soul, 20 s each, 60 s total, then
> muted idle autopilot), hotspot setup + file transfer, and GitHub
> OTA from v1.2 onward. **v1.1-or-older must USB-flash once first**
> (older builds cannot follow GitHub's download redirect). The
> segmented four-file USB flash preserves Wi-Fi, token, pairing and
> settings; the merged image at `0x0` spans NVS and **wipes** them
> (first flash / recovery only). See "Just want to create
> characters?" below for files, hashes and commands.
>
> OTA asset SHA256
> `8cb18ee084b9644b057d6a325d14acf92b6421993d60d87ff0650f3dac5efa17`
> (3,149,824 B); segmented zip SHA256
> `12e8bca4e0d049fa7e0447ac764faa30a1f7b2ac4c2e7f6c0be308a93bffab5d`
> (2,021,198 B).

## What is Marketplace House?

Marketplace House is a [Muse gadget](https://github.com/facebookincubator/muse-gadget-sdk)
built into a 3D-printed Marketplace house, made for the Marketplace team.
It puts an animated character on your desk that you can talk to: press
the button, ask Muse something, and get a reply on screen. Wider
production as swag for Marketplace members is being explored — that is
an exploration, not a decided production plan.

The gadget is an ESP32-S3 desk device (FNK0104B / ES3C28P board; see
[`HARDWARE.md`](HARDWARE.md)) with a 320×240 touch display. Beyond the
animated character it includes:

- **Push-to-talk to Muse** — hold/press BOOT, speak, read the reply.
- **Apps** (Home / Apps / Music / Settings tiles; only installed apps
  are listed, one at a time, red ✕ Exit + BOOT) — **Radio** (internet
  streams, character pane beside the utility stage, `LIVE` while
  playing), full-screen games **Mario**, **Raiden 雷霆战机**,
  **Taiko** and **Flappy** (Persona-5-style home with PLAY / AUTO
  PILOT / INSTRUCTION, hide-and-peek avatar guides, STAGES / ENDLESS
  where applicable, best scores in NVS; autopilot scores are not
  recorded), and **Clock/Timer** (see below). After a full idle cycle
  untouched, a random game runs muted on autopilot for 60 s.
- **Taiko** — everything song-related lives on SD song packs
  (`/music/taiko/<slug>/`); a built-in synthesized rhythmic-piano
  song works with no card. Drag-scrollable big song rows, VOL 1–10,
  and (v1.4+) wider 3-2-1 count-in windows.
- **Clock/Timer** — Home shows the time top-left; the Clock app has
  Clock and Timer modes with the avatar pacing beside the centred
  display, manual / timezone / NTP time (first Wi-Fi connection each
  boot auto-syncs NTP), a timer alarm that fires even if the app is
  closed, and guest cameos.
- **Home backgrounds** — Classic / Seaside Day / Cozy Room / Office
  in Settings → Background (choice saved in NVS), plus your own SD
  packs (`/backgrounds/<id>/bg.json` + `bg.rgb565`, raw 320×240
  RGB565) that can declare appended idle actions (`ddr` /
  `effortless` / `sweating` / `soul`, 3–30 s each, up to 6). Built-ins:
  Cozy Room appends `ddr` 10 s after the full idle cycle; Office
  replaces the cycle with only `effortless`, `sweating`, `soul`
  20 s each (60 s total, then muted idle autopilot); Classic and
  Seaside Day add none. See
  [`docs/design/sd-backgrounds.md`](docs/design/sd-backgrounds.md).
- **microSD MP3 player** — drop MP3s on the card and play them from the
  Music tab.
- **Phone-friendly setup + file transfer** — the first-boot wizard
  starts with Ana Bear's introduction, which reappears after a
  power-cycle until you Skip or complete it; then token → Muse
  pairing (which auto-connects Wi-Fi) → manual Wi-Fi only if there is
  no pairing. The setup hotspot lands on a welcome page with separate
  **Setup Wi-Fi** / **Setup Muse Token** / **File Transfer** pages
  (captive popup once; copyable `192.168.4.1` link for a computer;
  hotspot password fixed per device, not rotating). File Transfer
  accepts `.mchar` characters, `.mp3`s and Taiko-pack `.zip`s, which
  self-unpack to the SD card. Wi-Fi can also come from a `wifi.txt`
  on the card, and your Muse SDK token from the setup page or
  `token.txt` — no token is ever baked into firmware (see
  [`firmware/SD-TOKEN-HOWTO.md`](firmware/SD-TOKEN-HOWTO.md)).
- **GitHub OTA** — Settings → Software update, from v1.2 onward
  (v1.1-or-older: USB-flash once). A freshly installed image boots
  pending-verify and is marked valid on the first health signal
  (control WebSocket up, else Wi-Fi up with the main loop reached,
  else a short stable local run), so a tokenless/unpaired unit does
  not roll back. See [`docs/design/ota-update.md`](docs/design/ota-update.md).

## Characters

The default character is **Mapupu**, the Marketplace mascot. Also built
in: **Chubby Mapupu**, **Little Girl**, **Ana Bear**, and **Sketchy
Mapupu** — pick yours in Settings → Character (double-tap a card to
choose it). Each character performs a ~238 s idle animation cycle of
stands, dances, songs, and scenes. You can also load your own character
from the microSD card (`.mchar` files in `/characters/`), no reflash
needed.

## This repo

This repository is the Marketplace House project home:

- `firmware/sdk-overlay/` — the gadget firmware as an overlay on the
  public `muse-gadget-sdk` (board support, character picker, radio, SD
  music, Wi-Fi setup hotspot, first-boot wizard, SD token/Wi-Fi import).
- The **character engine and creation skill** (`engine/`, `cycle/`,
  `skill/character_creation/`) so anyone — working with their own Muse —
  can design a new animated character, prove it with automated gates and
  an adversarial review loop, and ship it as a selectable card or an
  SD-loaded character.
- The **contribution flow** (`characters/`, `CONTRIBUTING.md`) for adding
  your character to the shared firmware.
- The **developer guide** ([`docs/DEVELOPER_GUIDE.md`](docs/DEVELOPER_GUIDE.md))
  for firmware contributors: build/flash, simulation testing,
  independent review loops, memory/perf checks, the OTA self-check
  gate, and the beta-first release process.
- The **dev harness docs** for a developer's Muse —
  [firmware eval](docs/design/firmware-eval-harness.md),
  [avatar dev](docs/design/avatar-dev-harness.md), and
  [game dev](docs/design/game-dev-harness.md), and
  [simulation system](docs/design/simulation-system.md): how builds,
  characters, and games are evaluated and handed off.
  Development/evaluation process only; runtime contracts live
  in the per-component system design docs they reference.
- The **Marketplace Muse House skill**
  ([`skill/marketplace_muse_house/`](skill/marketplace_muse_house/SKILL.md))
  that teaches a user's Muse to operate the gadget: origin-device
  voice routing (timer/alarm/configure/status/appearance), spoken
  reply path, bubble captions, beta/stable updates, safe flashing,
  and troubleshooting. Point your Muse at it, or use the
  "Teach your Muse" page on the project site.

Status: v1.5 is the latest release (2026-12-16); see the status
note at the top. Per-component design docs: [`docs/design/`](docs/design/README.md).

**Deploying a customized character?** There are three ways —
easiest is the prebuilt firmware plus a `.mchar` file on the
microSD card, no build needed. Decision table and step-by-step for
all three: [`docs/DEPLOY-CUSTOM-CHARACTERS.md`](docs/DEPLOY-CUSTOM-CHARACTERS.md).

## Make your own character

Make your own animated character for the [Muse gadget](https://github.com/facebookincubator/muse-gadget-sdk) — an ESP32-S3 desk gadget with a 320×240 touch display — prove it with automated gates and an adversarial review loop, and build firmware with it as a selectable card.

This is a hobby project, licensed under the Apache License 2.0 (see `LICENSE`) — that license permits commercial use. Mapupu and the Marketplace badge are the project owner's artwork; the license grants no trademark rights and implies no endorsement.

**If you are someone's Muse (or any coding agent):** this repo lets you create a new animated character for the gadget (Rig2 capture-warp engine), prove it with automated gates and an adversarial review loop, render its full 238.4 s idle cycle, and add it as a selectable card in firmware you build yourself. Read this file first, then `skill/character_creation/SKILL.md` — that skill is the executable process; this README is the map and the non-negotiables.

## Just want to create characters? Use the prebuilt firmware

You do **not** need ESP-IDF or a firmware build to create and try
new characters. Flash the prebuilt tokenless firmware once, then
iterate by dropping `.mchar` files on the microSD card (or sending
them via the hotspot File Transfer page) and rebooting — no reflash
per character.

- Latest release: [v1.5](https://github.com/hengtelin/marketplace-muse-house/releases/tag/v1.5)
  (all builds: [Releases](https://github.com/hengtelin/marketplace-muse-house/releases)).
  The binaries are not committed to the git tree; to build from
  source instead, see `firmware/FIRMWARE-INTEGRATION.md`. Verify the
  SHA256 before flashing.
- **Already on v1.2 or newer?** Update over Wi-Fi: Settings →
  Software update → Check → Install. OTA writes only the inactive
  app slot, so Wi-Fi, token, pairing and settings survive. After the
  reboot, leave the gadget alone for about two minutes while the new
  image marks itself valid (rollback health gate, see
  [`docs/design/ota-update.md`](docs/design/ota-update.md)).
- **On v1.1 or older?** USB-flash once first — older builds cannot
  follow GitHub's download redirect, so OTA only works from v1.2
  onward. Use the segmented command below to keep your setup.
- **Segmented USB flash (preserves Wi-Fi/token/pairing/settings).**
  Download `muse-gadget-fnk0104b-v1.5-bootloader.bin`,
  `muse-gadget-fnk0104b-v1.5-partition-table.bin`,
  `muse-gadget-fnk0104b-v1.5-ota-data.bin` and
  `muse-gadget-fnk0104b-v1.5-ota.bin`
  (OTA asset 3,084,288 B, SHA256
  `3aab88f3497bfe8e5f6494c1a9d86409a0fc7c67af73845d5e90bdac31dc5499`),
  then run (check your serial port first — it changes):

  ```
  python -m esptool --chip esp32s3 -p COM4 -b 460800 --before default-reset --after hard-reset write-flash 0x0 muse-gadget-fnk0104b-v1.5-bootloader.bin 0x10000 muse-gadget-fnk0104b-v1.5-partition-table.bin 0x1d000 muse-gadget-fnk0104b-v1.5-ota-data.bin 0x20000 muse-gadget-fnk0104b-v1.5-ota.bin
  ```

  These segments skip the NVS partition (`0x11000`–`0x1d000`, where
  Wi-Fi, token and pairing live), so nothing there is erased.
- **Merged image (first flash / recovery only).**
  `muse-gadget-fnk0104b-v1.5-merged.bin` (3,215,360 B, SHA256
  `29bab339e37f7dd1041f4bdbaa6a5c414003ac86921d3c90b4e96e0a19d0c5fc`)
  written at `0x0` spans the NVS partition and **erases Wi-Fi,
  token, pairing and settings**. Correction to earlier docs: a
  merged reflash does *not* preserve them — use the segmented flash
  or OTA for updates. `erase-flash` likewise wipes everything.
- **Batch flashing many boards:** plug boards in one by one (up to
  ~3 at once on a powered hub), unplug finished ones, and the queue
  script keeps going with no confirmation clicks — it auto-detects
  each ESP32-S3 and its MAC (an ESP32-P4 board is never mis-flashed),
  does the segmented settings-preserving flash, logs every board to
  `flash-batch-log.csv`, and skips MACs already flashed with the
  same version (skips do not count toward the batch total; resume
  with the remaining count). A failed board can be replugged to
  retry without blocking the queue. See
  [`docs/design/batch-flashing.md`](docs/design/batch-flashing.md).
- Then create your character with the skill
  (`skill/character_creation/SKILL.md`), export it
  (`python3 firmware/sd-characters/export_mchar.py characters/<name> <name>.mchar`),
  copy the `.mchar` to `/characters/` on the microSD card (or upload
  it via hotspot File Transfer), reboot, and double-tap its card in
  Settings → Character.
- Your own Muse token is set up separately (setup-page token field
  or `token.txt` on the card — see `firmware/SD-TOKEN-HOWTO.md`);
  the prebuilt BIN contains nobody's token.

## Prerequisites

- A host machine with a C compiler (`cc`), Python 3 + Pillow, and ffmpeg (cycle video only). Phases 1–6 are entirely host-side.
- For building firmware yourself (phase 7): **your own `muse-gadget-sdk` checkout** and an ESP-IDF install that builds it. Character-only creators can skip this and use the prebuilt BIN above. plus an FNK0104B / ES3C28P-class board (ESP32-S3, 16 MB flash, 8 MB PSRAM, ILI9341 display, FT6336G touch) if you want to flash and verify on hardware. Board details, pin map, battery/SD specs, and quirks: [`HARDWARE.md`](HARDWARE.md).
- A reference for the character (image or description) and the owner's chosen name for the card.

## What is in this repo

- `HARDWARE.md` — the shared FNK0104B / ES3C28P board: pin map, display/touch notes, battery and microSD specs, memory budget, flashing, known quirks. Read it before touching board code or ordering parts.
- `skill/character_creation/` — the character-creation process: brief, rest capture, demo + gates, adversarial review loop, owner approval, full cycle, firmware card.
- `skill/marketplace_muse_house/` — the public operation skill for a user's Muse: voice routing, spoken replies, bubble captions, beta/stable, safe flashing, troubleshooting.
- `engine/` — the generic Rig2 capture-warp engine and the sample characters: Mapupu (Chubby frame), Little Girl, Ana Bear, Sketchy Mapupu, plus the SDF Mapupu path in the cycle template.
- `cycle/` — the 238.4 s idle-cycle template (dances, signs, songs, scenes) any character can be fitted into.
- `samples/` — reference demo GIFs. (The initial GitHub import omits the sample GIFs and rest-preview PNGs; they are regenerable with the `engine/make_*.py` and `engine/render_generic.py` scripts.)
- `characters/` — the contribution system: template, gate script, manifest. See `CONTRIBUTING.md` to add your character.
- `firmware/sd-characters/` — SD-loaded characters: the `.mchar` v1 format spec, exporter, and reference parser. Drop a `.mchar` file in `/characters/` on the card, reboot, and it appears as an extra card (up to 8); double-tap a card to choose it. (The sample `sketchy_sd.mchar` binary is omitted from the GitHub import; regenerate it with the exporter.)
- `firmware/` — integration guide, port script, SD setup how-to, and `firmware/sdk-overlay/`: the full set of SDK-side changes (character settings page, NVS character key, SD `token.txt`/`wifi.txt` import, Wi-Fi setup hotspot, first-boot wizard, internet radio + SD music, ES3C28P/FNK0104B board support) as an overlay tree against `facebookincubator/muse-gadget-sdk` (base commit in `firmware/sdk-overlay/BASE_COMMIT.txt`). The overlay is a modified subset of that Apache-2.0 SDK — see `NOTICE`. Copy it over your SDK checkout, or use it as the reference implementation.

**No token is in this repo, ever.** Firmware builds tokenless; each person puts their own `token.txt` (and optionally `wifi.txt`) on their microSD card — see `firmware/SD-TOKEN-HOWTO.md`. Never commit `token.txt`/`wifi.txt` (they are gitignored) or a `.bin` with a burned-in token.

## The process in one page

Full detail: `skill/character_creation/SKILL.md`. Phases:

1. **Brief + reference** — name, measured source proportions (numbers, not adjectives), deviation register, and a **standard body frame** choice: (a) Chubby Mapupu frame (`engine/char_mapupu.c`) for wide chubby sources, or (b) Little Girl / Ana Bear frame (`char_girl.c` / `char_ana.c`) for slim humanoid/animal sources. Most characters reuse a frame and change only details and art style. A custom frame is a flagged deviation needing owner approval.
2. **Rest capture + landmarks** — draw the neutral pose on the 256×160 stage (palette indices + part mask), generate `chars/<name>/rest_shape.h` + `landmarks.json`, write `char_<name>.c`, wire it into `rig.h`, `anim_generic.c`, `render_generic.py`, `census_check.c`. Touch no other character.
3. **Demo render + automated gates** — 14 s demo GIF under a new versioned name, then: rest identity (0 missing / 0 diffs), mask connectivity (one component), freshly-compiled census (interior = 0, incl. deep-lean window), motion-quality metric vs a solid-fill control, diff-only verification per fix round, light-background readability, loop seam, frames pulled from the delivered GIF itself, and a side-by-side likeness evidence pack.
4. **Adversarial review loop (mandatory)** — a fresh-context reviewer (never the builder) judges the phase-4 checklist from frame evidence. **Two hard gates: animation quality AND source likeness.** A smooth character with the wrong body fails; an accurate rest pose that tears in motion fails. The reviewer scores likeness feature by feature and may flag deviations but may **not accept** them — only the owner can. A PASS with unflagged deviations is invalid. Max 4 rounds, then escalate with remaining defects stated plainly.
5. **Owner approval** — send the passed demo + every flagged deviation. A terse "Ok" beside new questions is not approval; wait for explicit closure before cycle/firmware work.
6. **Full cycle** — add `char_<name>_cycle.c`, render the 238.4 s Rig2 cycle (5,960 frames), run the cycle gates (rest identity, demo equivalence 350/350, pose sweep, in-video census, SDF regression), verify five timestamps from the delivered MP4.
7. **Firmware card + tokenless build** — registry entry (below), host gates, tokenless build verified three ways, distinct versioned `.bin` name + byte size + SHA256.

Never hand-edit generated files: `rig_engine.c` ← `make_engine.py` (original Rig2 source not in repo; the shipped engine is already generated), `chars/*/rest_shape.h` ← `make_<name>.py`, `rig_cycle_engine.c` ← `make_rig_cycle_engine.py` (runnable from the repo). Every preview/file gets a distinct versioned name — reused names have flashed old builds and shown cached renders.

## Token rule (no exceptions)

- **Build tokenless.** Never embed, share, recover, or ask for anyone's SDK token. A tokened build is a separate step needing the owner's fresh explicit consent for that one build, scope stated.
- The owner supplies **their own** token as `token.txt` in the microSD card root; firmware imports it at boot (see `firmware/SD-TOKEN-HOWTO.md`). The file stays on the card, so the card is a credential — tell the owner that.
- Verify tokenless three ways: `CONFIG_GADGET_SDK_TOKEN=""`, the expected "No SDK token" build warning, and zero occurrences of the token prefix string in the merged binary. (The prefix check in firmware must be encoded so the plain prefix never lands in rodata — a plain char array was folded in and caught by exactly this check.)
- Note: a tokenless build **can** pair once the owner imports their token from SD. "Tokenless" means no token baked in, not "cannot pair".

## Quick verify (host, 1 minute)

```
cd engine
cc -O2 -Wall -I . census_check.c rig_engine.c char_mapupu.c \
   char_girl.c char_ana.c char_sketchy.c -lm -o census_check
./census_check ana        # expect: MAX interior=0
./census_check sketchy    # expect: MAX interior=0
python3 render_generic.py ana previews_ana_check.gif
```

The Ana reference demo (`samples/previews_ana_v4.gif`, 350 frames, 512×320; omitted from the initial GitHub import) is what those commands should reproduce in spirit.

## Adding a character card + building firmware

After phases 1–6 pass and the owner approves:

1. Add the Rig2 data (`engine/char_<name>.c` + `chars/<name>/rest_shape.h`) and cycle data (`cycle/char_<name>_cycle.c` + `extern` in `cycle_char.h`), per the skill and the two READMEs.
2. Extend `firmware/port_avatar.py`: copy the new cycle + rig files, add the character to the rest-shape loop, add an enum value (append only — the enum value is the NVS value, so existing boards keep their saved character), and add one row to `S_CHARACTERS[]` with the owner's exact display name.
3. Apply the SDK overlay to your SDK checkout (`rsync -a firmware/sdk-overlay/esp32/ <your-sdk>/esp32/`) — it carries the CMake sources, NVS clamp, settings character page, SD import, hotspot, and first-boot wizard. See `firmware/FIRMWARE-INTEGRATION.md` for what it implements.
4. Run `MUSE_GADGET_SDK=<your checkout> python3 firmware/port_avatar.py`, build tokenless with your SDK's board build command, verify tokenless three ways, and report the `.bin` under a distinct versioned name with byte size + SHA256. State plainly what is still device-only (real screen rendering, tap targets, page-open time, frame time under load, reboot persistence).
5. Flashing: check the board's serial port each time — it changes. For an update that keeps Wi-Fi/token/pairing/settings, use the segmented four-file flash (bootloader `0x0`, partition-table `0x10000`, ota-data `0x1d000`, ota `0x20000`) or GitHub OTA (v1.2+; v1.1-or-older USB-flash once). The merged image at `0x0` spans NVS and **wipes** Wi-Fi, token, pairing and settings — first flash / recovery only, as is `erase-flash`.

Rig2 characters are idle-only in v1: baked eyes/smile in every mode, no talking mouth or listening eyes. Keep a talking fallback character (the SDF Mapupu path) selectable, and say so in the UI.

## Add your character

Anyone can contribute a character: one folder under `characters/<name>/` plus a pull request, and merging adds a card to the next firmware build. Start from `characters/_template/`, follow `CONTRIBUTING.md` (submission contract) and `skill/character_creation/SKILL.md` (process + review loop), and run the mechanical gates before opening the PR:

```
python3 characters/check_character.py characters/<name>
```

Shipped characters and their NVS values (append-only, never reused or reordered) are listed in `characters/manifest.json`.

## License

Apache License 2.0 for the whole repository — see `LICENSE`. The SDK overlay under `firmware/sdk-overlay/` is derived from `facebookincubator/muse-gadget-sdk`, also Apache-2.0; see `NOTICE` for attribution and the list of modifications.

## Layout

See `MANIFEST.md` for every file and its purpose. Per-component
requirements, invariants, and their tests: `docs/design/` — design
docs are updated in the same commit as any behaviour change.
