# Contributing a character

Anyone can add a character. A character is mostly data, so a
contribution is one folder plus a pull request; merging it adds a
card to the next firmware build. Characters can also be loaded from
the microSD card at runtime (see "SD-loaded characters" below) — no
rebuild needed to try one on a board. For all deployment options
(microSD `.mchar` with the prebuilt firmware — the easiest — vs.
contributing here vs. building firmware yourself), see
[`docs/DEPLOY-CUSTOM-CHARACTERS.md`](docs/DEPLOY-CUSTOM-CHARACTERS.md).

**If you are a contributor's Muse:** follow
`skill/character_creation/SKILL.md` end to end. This file is the
submission contract; the skill is the process. Do not skip the
adversarial review loop because the mechanical gates pass — census
counts enclosed holes, and the defects owners actually catch
(silhouette tears, wrong proportions, stray face lines) are exactly
what the reviewer exists to find.

## 1. Pick a standard frame

Most characters reuse a proven body frame and change only details
and art style:

- **Chubby Mapupu frame** (`engine/char_mapupu.c`) — wide, chubby
  sources.
- **Little Girl / Ana Bear frame** (`engine/char_girl.c`,
  `engine/char_ana.c`) — slim humanoid/animal sources.

Frame choice is judged against the reference's measured
proportions; the wrong standard frame is a likeness fail. A custom
body frame needs an explicit recorded reason in the brief and is a
flagged deviation only the repo owner can accept — animation safety
or convenience is not a reason to silently change proportions.

## 2. Build it with the skill

Phases 1–6 of `skill/character_creation/SKILL.md`: brief with
measured proportions + deviation register → rest capture +
landmarks → demo GIF + automated gates → adversarial fresh-context
review loop (animation quality AND source likeness, feature by
feature, side-by-side evidence; reviewer flags deviations, never
accepts them; max 4 rounds) → owner approval → full 238.4 s cycle.

Every preview gets a distinct versioned name
(`previews_<name>_v<N>.gif`). Reused names have flashed old builds
and shown cached renders.

## 3. Submission folder

One folder, `characters/<name>/` (`<name>` lowercase
`[a-z][a-z0-9_]*`), containing exactly:

```
characters/<name>/
  brief.md                    frame choice, measured proportions,
                              deviation register; include lines
                              "outline: #RRGGBB" and "fill: #RRGGBB"
                              for the motion metric
  make_<name>.py              draws the rest capture
  char_<name>.c               rig character data (CHAR_<NAME>)
  char_<name>_cycle.c         238.4 s cycle character data
  chars/<name>/rest_shape.h   generated rest capture — never hand-edit
  chars/<name>/landmarks.json measured landmarks
  chars/<name>/rest_preview.png   (recommended)
  previews_<name>_v<N>.gif    approved 14 s demo, 512x320
  registry.txt                firmware registry entry snippet (below)
```

Start from `characters/_template/`. Sketchy Mapupu is the worked
example: her files live in `engine/` + `cycle/` today
(`make_sketchy.py`, `char_sketchy.c`, `chars/sketchy/`,
`char_sketchy_cycle.c`, and her approved demo GIF, regenerable with `engine/render_generic.py`) — a
submission folder is those same files gathered under
`characters/sketchy/` with a `brief.md` and `registry.txt`.

`registry.txt` is the exact snippet the maintainer pastes when
wiring the character into firmware, e.g.:

```
MUSE_PIXEL_CHARACTER_<NAME>_RIG2 = <next free value>,
{ "<Owner's exact label>", MUSE_PIXEL_RENDERER_RIG2, &CYCLE_<NAME>, "<name>" }
```

## 4. Run the mechanical gates

```
python3 characters/check_character.py characters/<name>
```

Prerequisites: `cc`, Python 3 with Pillow and numpy (no ffmpeg).
Expect ~1 minute (the motion metric runs on your demo and on the
control). Gates, all must PASS:

- **files** — required files + brief sections present.
- **demo** — GIF is 512×320, ~14 s.
- **census** — freshly compiled census over the demo loop,
  `MAX interior = 0`, including the deep-lean window. (The shipped
  Little Girl is a documented legacy exception at 48 px in the
  demo-only lean; new submissions must be 0.)
- **rest** — rendered neutral figure has no missing pixels vs the
  rest capture.
- **motion** — `notch_deep`, `toggle`, `flicker` mean/p95 within
  2× the solid-fill control (Ana v4 demo). The single worst frame
  is often the engine head-clamp switch — annotate it in the PR,
  don't threshold on it alone.

Paste the full gate output into the PR. A PASS here is the floor,
not the review.

## 5. Open the PR

Include: the submission folder, the demo GIF, gate output, the
review-loop verdicts (rounds + final PASS), the likeness scorecard
vs the reference, and every flagged deviation stated plainly.
Review criteria:

- Mechanical gates PASS (above), output attached.
- Reviewer PASS on both hard gates: animation quality and source
  likeness. No unflagged deviations; flagged ones need the repo
  owner's explicit acceptance.
- Distinct versioned preview names; frames verified from the
  delivered GIF itself.
- No tokens, no personal paths/names, no `.bin` files. Firmware
  builds tokenless; each person supplies their own `token.txt`
  on SD (see `firmware/SD-TOKEN-HOWTO.md`).

## 6. What merging does

The maintainer wires the character in (engine + cycle data,
`firmware/port_avatar.py`, registry row, NVS clamp — see
`firmware/FIRMWARE-INTEGRATION.md`) and it appears as a new card in
the next firmware build. **NVS values are append-only:** a new
character takes the next free value; existing values are never
reused or reordered, so saved choices on already-flashed boards
keep meaning the same character. `characters/manifest.json` is
updated in the same PR that ships the character.

Rig2 characters are idle-only in v1 (baked eyes/smile, no talking
mouth). The SDF Mapupu card remains the talking fallback.

## SD-loaded characters

**Character-only creators:** you do not need ESP-IDF. Flash the
prebuilt tokenless BIN once (`muse-gadget-fnk0104b-tokenless-rig2-charpage-ana-sketchy-setup-step1-tokenpage-20261210-merged.bin`, 2,953,216 bytes, SHA256
`53b715e8c5fc1c51bfeb461ee2bcd96164a351ebeaea0662968f4212bbf8db24`; published by the maintainer as a GitHub Release asset —
verify the hash, check your serial port, no `erase-flash`), then
iterate via `.mchar` files on the microSD card as below.

A contributed character package can be exported to a single
`.mchar` file and loaded from the microSD card — no firmware
rebuild:

```
python3 firmware/sd-characters/export_mchar.py characters/<name> <name>.mchar
```

Copy the file to `/characters/` on the card (filename stem must
equal the character id inside the file), reboot, and it appears as
an extra card after the built-ins in Settings → Character (and in
the first-boot wizard). Up to 8 SD characters load; invalid files
are skipped with a note, never a crash. **Double-tap a card to
choose it** (single tap only highlights; a Done fallback remains).
If a selected SD character's card is removed, the gadget falls back
to Mapupu and restores the selection when the card returns. Format
spec and limits: `firmware/sd-characters/README.md`. The exporter
never compiles contributed C; host gates above still apply before
sharing a `.mchar`.

## Design docs and push checklist

Per-component design docs live in `docs/design/` — requirements,
invariants (bugs to avoid, with incident origins), and a test link
per invariant. Rules:

- A behaviour change updates its component design doc **in the
  same commit**; design docs are kept up to date on every push.
- A new invariant needs a linked unit/simulation test, or an
  explicit HARDWARE-GATED check / GAP with proposed test. No fake
  coverage.
- A bug fix adds the invariant that would have caught it.
- Before pushing: run the linked tests, check status lines are
  still truthful, secrets scan clean (no tokens, `token.txt`,
  `wifi.txt`, `.bin`, personal names/paths). Full checklist:
  `docs/design/README.md`.
