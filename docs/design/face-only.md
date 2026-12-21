# Face-only mode (`.mface`) — design

Status: Phase 0+1, published as beta prerelease v1.6.2-beta.6
on Lin's go 2026-12-20, embedded version 1.6.2-beta.6, stacked
on beta.5 (right-column bubble). Beta channel only; board
checks owed (shell alignment/tint, PSRAM, OTA no rollback).

## What it is

An opt-in face-only Home: a parametric face (eyes/nose/mouth/
cheeks/brows) drawn full-screen, no body, no background. Built
for printed shells whose window provides the character — the
first preset, `shell_mascot` ("Electric Mouse", generic naming
only), is calibrated for a 60x45 mm shell window with r10 mm
cheek discs over the lower corners: eyes at design x108/212
y138, mouth y188 (low and inward, clear of the discs), physical
cheeks (screen draws none), filament-yellow background
(`#FFCB05`, authored as plain RGB; the display path handles the
panel's BGR order and this buffer uses the same normal RGB565
packing as the proven home-background buffer). Tint calibration
absorbs filament/brightness mismatch on the real shell; one
photo calibration on hardware still owes exact window mapping.

Legacy behaviour is unchanged unless a face is explicitly
selected. Selecting a character leaves face mode; selecting a
face leaves the character selection untouched underneath.

## Data format

Authoring JSON = profile + sparse overrides
(`tools/muse/faces/*.json`); `tools/muse/make_mface.py` flattens
inheritance into the binary `.mface` record (<1 KiB, CRC32,
strict validation, no allocation beyond a fixed 204 B struct —
same rules as `.mchar`). Geometry is per-mille of 320x240.
Profiles: `shell_mascot`, `mascot`, `terminal`. An unknown
profile is refused (`MFACE_ERR_PROFILE`): the face is not
selected and the previous character stays, never a broken
screen. Unknown skippable TLVs (>=0x8000) are skipped; unknown
critical sections, duplicates, trailing bytes reject. Per-state
expression overrides (eye_open/gaze/brow/mouth_scale/
cheek_alpha) are sparse with inherit sentinels. Calibration
(offset x/y, scale, tint) is NVS state per face id, never in
the file, so re-pushing does not clobber alignment.

Three built-in presets are compiled in (face mode needs no SD):
`shell_mascot`, `mascot`, `terminal`. SD faces load from
`/faces/*.mface` at boot inside the one SD mount (max 8,
filename stem must equal id, invalid files skipped with a
note), and hot-load/replace via `file.put_url kind:"face"`
(HTTPS, 16 KiB download cap, 1 KiB parser cap, atomic
tmp+rename install with .bak restore and verify-after-write,
optional select). `unit.get_config` reports `face` + `faces`;
`unit.configure` accepts `face` (id/name, or null to leave
face mode).

## Selection and persistence

NVS namespace `muse`: `face_sel` record
(`<id>\n<character_key>\n<char_sd_id>`) + `face_cals` blob.
The character snapshot means picking a character on older
firmware (which does not know `face_sel`) supersedes the face
instead of resurrecting it on re-upgrade. A saved SD face that
is missing/invalid this boot keeps its record but is not
active; the character shows. OTA and segmented flash preserve
NVS, so selection + calibration survive both.

Faces appear in the character picker after the characters
("Face: <name>" cards, rendered previews, single-tap highlight /
double-tap select, Done completes the highlight or keeps
current writing nothing). The wizard grid stays characters-only.
Settings home Character row shows "Face: <name>" in face mode.

## Home behaviour

Pager unchanged (Clock|Home|Apps|Music|Settings). Home shows
the face full-screen, rendered into the shared home-background
buffer (zero added PSRAM; background repaints on exit) only
when the quantised frame key changes. Voice states map to
expressions: idle (blink 3.7 s + gaze wander), listening,
thinking, speaking (mouth from smoothed audio level), happy
(pet reaction), sleep (long idle / off), error (X eyes). Idle
autopilot is disabled in face mode. The beta.5 right-column
bubble (x136..312, y33..118, 20x7) shows immediately — no
run-left; while it is up the face shifts left/down and shrinks
(offset -44/+30, scale -18%) so eyes/mouth clear the bubble,
and shell-cheek alignment pauses until it clears. Tap on the
face = pet/happy. Chrome text flips dark on light face
backgrounds.

## Face app (Apps > Face, beta)

Utility app (core red Exit + BOOT): built-in + SD face list
(big 48 px rows, drag scroll, selected check, skipped-file
note), expression preview cycling every 1.4 s (tap to step),
Use-this-face select, per-face alignment steppers (offset X/Y,
scale %, tint; persisted immediately), Delete SD face with
tap-again confirm (refused while music plays). Preview buffer
160x120 RGB565 PSRAM allocated once at app build.

## Performance / memory

Renderer: primitives into the existing buffer, zero hot-path
allocation, dirty-key redraws only. Static additions: SD spec
registry 8x204 B + calibration records + selection (~2.5 KB
BSS); preview buffer 38,400 B PSRAM (Face app build). No
character-cycle rendering underneath in face mode.

## Out of scope (later phases)

Authoring skill flow, hotspot `.mface` upload, FACE2 TLV
embedding in `.mchar`, extras (whiskers/freckles), custom
sprite eyes/mouth, Clock-page/alarm face replacement, night-dim
floor for filament match.
