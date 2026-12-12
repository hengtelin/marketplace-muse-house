# Deploying a customized character

There are three ways to get your own character onto a Marketplace
House gadget, easiest first. Most people want **Way 1**: flash the
prebuilt firmware once, then add characters as files on the microSD
card — no build tools, no reflash per character.

> **Status:** the current prebuilt firmware (Step 1 + token page,
> 2026-12-10) is a GitHub **pre-release**, pending its final board
> check (setup-page token entry, wrong-password retry, and
> correct-password join). The previous build's hotspot, audio, SD
> characters, and double-tap selection are verified on hardware.
> Nothing here needs a token baked into firmware — see
> [Token setup](#token-setup-separate-from-characters) below.

## Which way should I use?

|  | Way 1: microSD `.mchar` | Way 2: contribute to this repo | Way 3: build firmware yourself |
|---|---|---|---|
| **Best for** | Trying your own character on your own gadget, iterating fast | Sharing a character with everyone; it becomes a built-in card | Changing firmware behaviour beyond characters |
| **Build tools needed** | None (prebuilt BIN) | None to submit; maintainer builds | ESP-IDF + your own `muse-gadget-sdk` checkout |
| **How the character ships** | One `.mchar` file in `/characters/` on the card | Merged PR → compiled into the next firmware build | Compiled into your own local build |
| **Update path** | Replace the file, reboot | Wait for / flash the next release | Rebuild and reflash |
| **Who gets it** | Only gadgets with your card | Every gadget on that firmware | Only gadgets you flash |
| **Limits** | Up to 8 SD characters; no hot-swap (reboot to load) | Review + gates; append-only card values | You own the build, flashing, and verification |

Whichever way you choose, **creating** the character is the same
process: read [`skill/character_creation/SKILL.md`](../skill/character_creation/SKILL.md)
first, reuse a standard body frame (Chubby Mapupu, or Little
Girl / Ana Bear) and change only details and art style, pass the
automated gates (`python3 characters/check_character.py
characters/<name>`), and clear the adversarial review loop —
animation quality *and* source likeness. The ways below differ only
in how the finished character is deployed.

---

## Way 1 (easiest): prebuilt firmware + character on microSD

Flash once, then iterate by copying files. No ESP-IDF, no firmware
build, no reflash per character.

**Prerequisites:** an FNK0104B / ES3C28P-class board (see
[`HARDWARE.md`](../HARDWARE.md)), a FAT32 microSD card, a USB cable,
and Python with `esptool` for the one-time flash.

### Steps

1. **Download the prebuilt BIN** from the
   [step1-tokenpage-20261210 pre-release](https://github.com/hengtelin/marketplace-muse-house/releases/tag/step1-tokenpage-20261210)
   (or a newer build from
   [Releases](https://github.com/hengtelin/marketplace-muse-house/releases);
   pre-release pending its final board check):
   `muse-gadget-fnk0104b-tokenless-rig2-charpage-ana-sketchy-setup-step1-tokenpage-20261210-merged.bin`
   (2,953,216 bytes). It is **tokenless** — no SDK token inside.
2. **Verify it before flashing** — SHA256 must be
   `53b715e8c5fc1c51bfeb461ee2bcd96164a351ebeaea0662968f4212bbf8db24`.
   If a newer release supersedes this one, use the size and hash in
   that release's notes instead.
3. **Flash once.** Check your serial port first — it changes
   (Windows `COMx`, `/dev/cu.usbmodem*` on a Mac). Do **not** use
   `erase-flash` for updates; it wipes pairing and character choice.
   A normal reflash preserves both.

   ```
   python -m esptool --chip esp32s3 --port COM4 --baud 460800 write_flash -z 0x0 muse-gadget-fnk0104b-tokenless-rig2-charpage-ana-sketchy-setup-step1-tokenpage-20261210-merged.bin
   ```

4. **Create your character** following
   [`skill/character_creation/SKILL.md`](../skill/character_creation/SKILL.md)
   (standard frame first, gates, review loop, owner approval), as a
   package under `characters/<name>/` — start from
   `characters/_template/` and see [`CONTRIBUTING.md`](../CONTRIBUTING.md).
5. **Export it to one `.mchar` file:**

   ```
   python3 firmware/sd-characters/export_mchar.py characters/<name> <name>.mchar
   ```

   The exporter parses the package data; it never compiles or
   executes contributed C.
6. **Copy the file to `/characters/` on the microSD card.** The
   filename stem must equal the character id inside the file, or it
   is skipped with a note in Settings → Character.
7. **Reboot.** Your character appears as an extra card after the
   built-ins in Settings → Character (and in the first-boot
   wizard). **Double-tap the card to choose it** — a single tap
   only highlights; the Done fallback also works.

To update the character, export a new `.mchar`, replace the file on
the card, and reboot. To try someone else's character, copy their
`.mchar` the same way — run the host gates before sharing or
trusting a file, since the device validates structure and renderer
safety, not artistic quality.

### Limits

- At most **8** SD characters load; only the first 64 entries in
  `/characters/` are examined, and each file is at most 64 KiB.
- Invalid files are skipped with a Settings note; boot never blocks
  on them. Built-in ids (`mapupu`, `chubby`, `girl`, `ana`,
  `sketchy`, …) are reserved and reject.
- **No hot-swap:** characters load at boot. Inserting or removing
  the card while running changes nothing until reboot.
- If your selected SD character is missing or invalid at a later
  boot, the gadget falls back to Mapupu and says so in
  Settings → Character; the selection is remembered, so reinserting
  the card and rebooting restores it. Choosing any built-in clears
  the saved SD selection.
- Rig2 characters are idle-only in v1 (baked eyes/smile, no talking
  mouth); the SDF Mapupu card remains the talking fallback.
- Format details: [`firmware/sd-characters/README.md`](../firmware/sd-characters/README.md).

---

## Way 2: contribute the character to this repo

Your character becomes a built-in card in the next firmware build,
available on every gadget — no card file needed.

**Prerequisites:** the character package from the skill process
(above), plus a GitHub account for the pull request. No ESP-IDF
needed to submit.

### Steps

1. Build the character per
   [`skill/character_creation/SKILL.md`](../skill/character_creation/SKILL.md):
   standard frame, demo + gates, adversarial review PASS with
   likeness scorecard, deviations flagged for the owner.
2. Assemble the submission folder `characters/<name>/` per
   [`CONTRIBUTING.md`](../CONTRIBUTING.md) (brief, generator,
   character + cycle data, rest capture, versioned demo GIF,
   registry entry).
3. Run the mechanical gates and fix everything they flag:

   ```
   python3 characters/check_character.py characters/<name>
   ```

4. Open a pull request with the demo, gate output, likeness
   scorecard, and any flagged deviations.
5. On merge, the maintainer wires the character in (engine + cycle
   data, port script, registry row) and it appears as a new card in
   the next firmware build. Card values in
   `characters/manifest.json` are **append-only** — never reused or
   reordered — so saved choices on already-flashed boards keep
   meaning the same character.

**Update path:** changes to a shipped character go through the same
PR process and land in a later build; users get them by flashing
that release (normal reflash, no `erase-flash`).

**Limits:** review takes maintainer time; the character must pass
the same gates as the built-ins (census interior = 0, motion within
2× the control, rest identity, likeness); Rig2 idle-only limits
above still apply.

---

## Way 3: build the firmware yourself

For firmware changes beyond characters — or if you want a character
compiled into a build only you control.

**Prerequisites:** your own
[`muse-gadget-sdk`](https://github.com/facebookincubator/muse-gadget-sdk)
checkout, an ESP-IDF install that builds it, and the board. This is
the only way that needs a toolchain.

### Steps

1. Apply this repo's SDK overlay to your checkout
   (`rsync -a firmware/sdk-overlay/esp32/ <your-sdk>/esp32/`); it
   carries the character page, SD import, hotspot, first-boot
   wizard, radio/SD music, and board support. What it implements:
   [`firmware/FIRMWARE-INTEGRATION.md`](../firmware/FIRMWARE-INTEGRATION.md).
   Board pin map, memory budget, and quirks:
   [`HARDWARE.md`](../HARDWARE.md).
2. Add your character's Rig2 + cycle data and registry row
   (append-only value), per the skill's phase 7 and
   `firmware/FIRMWARE-INTEGRATION.md`.
3. Run the host gates, then build **tokenless** with your SDK's
   board build command. Verify tokenless three ways
   (`CONFIG_GADGET_SDK_TOKEN` empty, "No SDK token" warning, zero
   token strings in the merged binary), and report the `.bin` under
   a distinct versioned name with byte size + SHA256.
4. Flash with the same esptool command as Way 1 (check the port;
   no `erase-flash` for updates).
5. Per the push checklist in [`CONTRIBUTING.md`](../CONTRIBUTING.md),
   a behaviour change updates its component design doc in
   [`docs/design/`](design/) in the same commit, and a new
   invariant needs a linked test or a hardware gate.

**Update path:** rebuild and reflash; your users (if any) flash your
BIN the same way as Way 1, step 3.

**Limits:** you own build reproducibility, hardware verification
(real screen, tap targets, frame time under load, reboot
persistence), and the internal-RAM budget — plain statics land in
internal RAM, not PSRAM (see `docs/design/boot-and-memory.md` and
`tools/check_ram_budget.py`). Never embed, share, or recover
anyone's SDK token in a build.

---

## Token setup (separate from characters)

Characters deploy without any token. Pairing the gadget with your
Muse account needs **your own** SDK token, set up per person —
never baked into a shared BIN. Create one at
[gadgets.muse.ai](https://gadgets.muse.ai/settings/sdk-tokens)
(Account → SDK tokens), then either paste it into the optional
token field on the Wi-Fi setup page (token-only submit works), or
save it as `token.txt` in the microSD card root before powering on.
Full guide: [`firmware/SD-TOKEN-HOWTO.md`](../firmware/SD-TOKEN-HOWTO.md).
The card then carries a credential — treat it that way, and never
commit `token.txt` / `wifi.txt` (both are gitignored).
