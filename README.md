# Marketplace House

> **Status (2026-12-10, Step 1):** Step 0d (hotspot QR rendering and
> phone join, audio heap fix, QR text fallback) was verified on
> hardware on 2026-12-09. Step 1 adds "Joining…" termination — a
> submit-armed ~40 s deadline with on-screen countdown, failure
> reason, and same-name/password hotspot return, plus a keeper gate
> so saved-but-wrong credentials are not retried under the retry
> AP — and optional SDK-token entry on the setup-hotspot page
> (token-only submit included; `token.txt` still works). Step 1 is
> built and host-gated; hardware verification is still pending, and
> it is not yet batch-verified across multiple boards. `wifi.txt` on
> the microSD card root (line 1: your 2.4 GHz SSID, line 2:
> password; reboot to import) remains an alternative Wi-Fi path.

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
- **Internet radio** — built-in ad-free MP3 streams, tap a station to play.
- **microSD MP3 player** — drop MP3s on the card and play them from the
  Music tab.
- **Phone-friendly setup** — a first-boot wizard walks through pairing,
  Wi-Fi, and character choice. Wi-Fi can be set up from your phone via a
  hotspot QR code, or by putting a `wifi.txt` file on the microSD card.
  Your Muse SDK token can be pasted on that same setup page, or go on
  the card as `token.txt` — no token is ever baked into firmware (see
  [`firmware/SD-TOKEN-HOWTO.md`](firmware/SD-TOKEN-HOWTO.md)).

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

Status: Step 1 built 2026-12-10, hardware verification pending; see
the status note at the top.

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
iterate by dropping `.mchar` files on the microSD card and rebooting
— no reflash per character.

- Prebuilt BIN: `muse-gadget-fnk0104b-tokenless-rig2-charpage-ana-sketchy-setup-step1-tokenpage-20261210-merged.bin`
  (2,953,216 bytes, SHA256 `53b715e8c5fc1c51bfeb461ee2bcd96164a351ebeaea0662968f4212bbf8db24`, tokenless — no SDK token inside)
- Where to get it: download it from the
  [step1-tokenpage-20261210 pre-release](https://github.com/hengtelin/marketplace-muse-house/releases/tag/step1-tokenpage-20261210)
  (all builds: [Releases](https://github.com/hengtelin/marketplace-muse-house/releases)).
  It is a pre-release pending its final board check. The binary is
  not committed to the git tree; to build from source instead, see
  `firmware/FIRMWARE-INTEGRATION.md`. Verify the SHA256 above
  before flashing.
- Flash once (check your serial port first — it changes; do not use
  `erase-flash` for updates, it wipes pairing and character choice):

  ```
  python -m esptool --chip esp32s3 --port COM4 --baud 460800 write_flash -z 0x0 muse-gadget-fnk0104b-tokenless-rig2-charpage-ana-sketchy-setup-step1-tokenpage-20261210-merged.bin
  ```

- Then create your character with the skill
  (`skill/character_creation/SKILL.md`), export it
  (`python3 firmware/sd-characters/export_mchar.py characters/<name> <name>.mchar`),
  copy the `.mchar` to `/characters/` on the microSD card, reboot,
  and double-tap its card in Settings → Character.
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
5. Flashing: use esptool `write_flash -z 0x0 <merged.bin>` on the board's serial port (check the port each time — it changes). A normal reflash preserves NVS (saved character, pairing); `erase-flash` wipes both — don't use it unless starting over.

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
