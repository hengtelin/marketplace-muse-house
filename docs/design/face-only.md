# Face-only mode (`.mface`) — design

Status: Phase 0+1, published as beta prerelease v1.6.2-beta.8
on Lin's go 2026-12-20 (embedded 1.6.2-beta.8, tokenless,
one *-ota.bin + segmented zip; stable devices never see it),
stacked on beta.7 (clean face, top bubble, micro-expressions).

## What it is

An opt-in face-only Home: a parametric face (eyes/nose/mouth/
cheeks/brows) drawn full-screen, no body, no background. Built
for printed shells whose window provides the character — the
first preset, `shell_mascot` ("Electric Mouse", generic naming
only), is calibrated for a 60x45 mm shell window with r10 mm
cheek discs over the lower corners: eyes at design x108/212
y118, mouth y182 (clear of the discs), physical cheeks (screen
draws none), filament-yellow background (`#F2A81C`, authored
warmer/deeper as plain RGB; the display path handles the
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
cheek_alpha) are sparse with inherit sentinels. For
`shell_mascot`, cheek mode is physical-only: exporter and parser
force `physical`, and cheek intensity is ignored. Calibration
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
autopilot is disabled in face mode. Dialogue uses a top overlay
bubble (x32..288, y33..74, 30x3, bottom tail to y84) instead of
the character-mode right column: the face stays centred/full
size, eyes/mouth clear the bubble, and shell-cheek alignment
never pauses. Character mode keeps the beta.5 right-column
20x7 bubble and run-left unchanged. Reply paging geometry
switches with the layout (face 30x3, character 20x7); recognised
questions wrap 30x3 in face mode and 20x6 in character mode.
Owner styling is preserved: white character bubble with a
bottom-centre tail toward the face, pale-green user bubble with
a bottom-right tail toward the viewer. Tap on the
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

## beta.7 (stacked beta.6): shell colour, face position, clean face

Lin's board photo (2026-12-20): screen yellow neon green-yellow
(sampled hue ~54) against the Bambu Yellow shell (hue ~40),
forehead huge, eyes low, mouth on the cheek line, and setup/status
content floating over the face.

- shell_mascot bg FFCB05 -> F2A81C (authored warmer/deeper; the
  panel brightens/greens, so this lands on the shell). Tint
  calibration redefined: + steps warm (green falls fastest),
  - steps cool toward lemon, range +-8 (was +-5, wrong direction
  for hue). Verify on board photo; one notch more orange only if
  still green.
- Eyes raised 20px (y138 -> y118), mouth raised 6px (y188 ->
  y182), nose between (y150). Variants eye 0/12/20/28 x mouth
  0/6/12 simulated in shell composite; reviewer chose 20/6:
  eye-28 strands the nose / detaches from cheeks, mouth-12 makes
  cheeks read as separate balls, mouth-0 has no bubble-shift
  clearance.
- Clean face: face-mode Home at idle hides clock, status row
  (wifi/ble/battery), state/name (setup guidance), page dots and
  button icons. Tap toggles metadata overlay for 10 s (tap again
  hides); entering face mode reveals 3 s for discoverability.
  Exceptions always visible: voice states, dialogue bubble,
  ringing alarm/timer, pairing card, low battery (<=15%, not
  charging). Tap is CLICKED-only, pager swipe never flashes it.
  Metadata text is dark on light faces (contrast checked in sim).

### beta.7 micro-expressions (idle variety)

Parameterised params layer (eye_shape round/arc_b2/heart/star/
spiral/x/half/wink, mouth_shape o/wave/flat/omega/open_smile,
glyph ?/Zzz/sparkle/sweat, brow_asym, bounce_dy, cheek_puff).
Idle scheduler: 1.8 s micro every 14 s bucket, hashed pick of
wink/puzzled/side-glance/yawn/surprised/love/excited/dizzy/shy/
determined; night (22:00-07:00, clock set) only wink/puzzled/
side-glance/yawn. Blink-mask transition (eyes dip 180 ms at
both ends). Speaking mouth_open overrides mouth_shape; micro
only in idle. Sad/comfort deliberately excluded from idle
(default off). Roadmap: authored per-face expression tables in
.mface (eye_shape/mouth_shape/glyph overrides), terminal ASCII
mapping (^^, **, @@, -_-), 150-250 ms morph between shapes,
voice-triggered expressions (unit.action), cheek-puff scale on
screen-cheek presets.

Physical-cheek rule (Lin, 2026-12-20): a printed shell already
provides the cheeks, so `shell_mascot` never draws virtual blush,
cheek puff, or a cheek highlight in any expression. The exporter
forces physical mode and drops authored cheek intensity; the
parser normalises hand-crafted shell files to physical; parameter
resolution and micro-expressions clear puff/alpha; and the
renderer independently suppresses both regular screen cheeks and
the puff overlay for physical/shell faces. Mascot (screen cheeks)
and terminal (none) may still use the optional virtual puff.

### beta.8 encouragement phrases (praise / emotional value)

The face occasionally says something kind in the top bubble at
idle (Lin, 2026-12-20: "Pika Pika, don't work too hard",
"remember to drink water", plus praise / emotional value
overall). Default every ~5 min randomised 4-6 min (Lin's
cadence), text only -- no voice option at this cadence, speaker
setting untouched. Tap dismisses, auto-hide 6 s. Quiet at night
(22:00-07:00 when the clock is set), during voice states, while
an alarm/timer rings or a timer runs, asleep, off Home, or when
another caption owns the bubble. First phrase comes one full
interval after entering face mode, never on boot; the Face app
has "Show one now" for discoverability/testing. Interaction in
the last 30 s defers a due phrase 75 s; two sub-2 s dismissals
in a row stretch the next interval x3 once ("not now" respected
without a snooze UI).

Pool: 28 built-ins across praise / care / encouragement / humor
(praise weighted first: "You're doing great", "Proud of you",
"You've got this", "Small steps count"...; care as invitations,
not commands: "Sip of water?", "Shoulders down, sit tall").
Shuffle-bag draw (every phrase once before reshuffle) with
category rotation (never the same category twice in a row),
because at 12/hour repetition is what turns kind into nagging.
Shell face: Lin's two lines verbatim join the bag, plus ~50%
intermittent "Pika!" decoration over the shared pool (every
phrase would be catchphrase spam). Terminal: terse "> " log
voice, no fake WARN/ERROR framing. Mascot: plain warm pool.

Settings in the Face app: Cheer phrases On/Off, Every ~5/15/30
min, Show one now (NVS cheer_on / cheer_min, default on/5).
Custom phrases: /sdcard/phrases.txt, one per line, <=60 chars,
printable ASCII, max 32 lines, replaces the built-in pool; read
only when the card is already mounted (the UI tick never mounts
SD for a phrase), longer/non-ASCII lines skipped, never
truncated mid-word. Fewer than ~8 custom lines will repeat
obviously at 5-min cadence.
