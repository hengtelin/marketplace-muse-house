# Face-only mode (`.mface`) — design

Status: Phase 0+1, published as beta prerelease v1.6.2-beta.13
on Lin's go 2026-12-21 (embedded 1.6.2-beta.13, tokenless,
one *-ota.bin + segmented zip; stable devices never see it),
stacked on beta.12 (spoken replies without hosting via
audio.play_data).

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

### beta.9 face night follows system night mode

Lin, 2026-12-20: the face was basically always sleeping in the
evening. Root cause was independent clock weighting: micro-
expressions used the quiet set, cheer phrases were suppressed,
and long idle (>180 s) showed the sleep face whenever the clock
said 22:00-07:00, regardless of the Settings night mode toggle.

beta.9 removes that independent weighting. All three behaviours
now share the exact backlight gate, `muse_night_active(enabled,
clock_set, minute)`: quiet micro set (wink/side-glance/yawn/shy),
cheer suppression, and long-idle sleep face happen only while
night mode is enabled AND inside 22:00-07:00 AND the clock is
set. Night mode off = daytime behaviour at any hour (full micro
set, cheer every ~5 min, awake idle face at 22:42). Clock unset
= no night, same as dimming. Screen sleep / sleep timer are
unchanged and still own the dark screen.

Sync state is visible: Settings > Display "Now" reads e.g.
"50% night, face quiet" / "100%, face awake", and the Face app
shows "Night: on, face quiet now" / "Night: on, face awake
(day)" / "Night: off, face awake" under the cheer controls.

### beta.9 Bangboo face preset + Face app polish

Fourth built-in preset `bangboo` (profile 3, append-only) for the
printed Bangboo front patch v12: 75x92 patch, window 63x51
(x6..69, y30..81), bone-white hood pillars/top, orange scarf top
y32 overlapping the window bottom ~2 mm, physical 01/STAFF/glove
crosses below the window and ears above. The screen draws only
the dark face panel inside the hood (warm grey bg, lime hollow
ring eyes, no mouth; see revision below). No virtual scarf/01/STAFF/ears/hood/cheeks:
cheek_mode is forced physical in the parser like shell_mascot,
and micro cheek puff is suppressed. New flag RING_HOLLOW removes
the ring centre dot for this preset only (terminal unchanged).
Face app: clearer header/sections, night-sync label refreshes
on open and per tick.

Revised vs the original (Lin, 2026-12-21, ZZZ sticker language):
warm grey face #2B2928, lime #AEEA00 ring eyes 66px dia / 11px
ring at x104/216 y128, and NO mouth in any state (new
MFACE_MOUTH_NONE; the original's mouth is scarf-hidden).
Listening B: rings grow to 72px, gaze toward the speaker, three
emphasis ticks pulse at the ear side (no phone/mic icon, no
sound arcs). Speaking: rings scale/pulse with the audio
envelope to 80px + outer pulse ring. Thinking gaze up-right +
dots, happy arc eyes + music note, surprised 80px rings + !,
dizzy spiral, love heart eyes, sleep shallow arc + Zz, error
red X. Exporter profile defaults mirror the preset exactly
(tools/muse/faces/bangboo.json).

### beta.9 Settings A grouped headers + back hit area

Settings home regrouped (Lin approved A): Muse & Connection
(Wi-Fi/Muse/Bluetooth/Setup guide/Teach/File transfer),
Appearance (Character/Face/Background/Display, distinct icons),
Device (Sound/Sleep/Time/Battery), System (Software update,
About version line), Power off separated by a spacer. Header +
rows share a column box; home scroll position is saved on nav
and restored on return; page ids/targets unchanged. Face row
shows On Home/Off and opens the character/face picker.

Back/Exit hit areas enlarged (feedback: hard to tap): Settings
back 44x44 -> 72x56 + 12 px ext click (~96x68 hit; compact
pages 80x64, ext 0 so row 1 is not stolen, top-left edge
strip, arrow visual centred); Apps/Clock/Face core Exit
72x30 -> 76x36 + 14 px ext click (~104x64). Swipe-right back
and pager gestures unchanged; ext area stays in the header band
so list rows below are not stolen.

### beta.10 clean face everywhere, Customize app, Settings two-layer

Beta.9 feedback (Lin, 2026-12-21): Bangboo face seemed to have
no hide-UI, the Face app menu was cluttered, and Settings
group-snap scrolling jumped to the next group instead of
scrolling within it. Root cause of the hide-UI report: the
clean-face gate treated any dialogue bubble as an exception, so
every cheer phrase (about every 5 min) brought clock/status/
dots/state/speaker back for 6 s. The gate never differed by
preset; cheer kept interrupting it.

beta.10: clean face for all presets (metadata re-applied while
clean, tap shows it 10 s; voice/system bubble, ringing,
low-battery and pairing remain exceptions). A cheer bubble is
not an exception: bubble only, metadata stays hidden through
show/dismiss/auto-hide, and tap-dismiss has no metadata flash.

Selection moves to one door: a Customize app pinned first in
Apps with Character / Face / Background entries (list, preview,
Use; Character Use exits face mode, Face Use enters face-only
Home, Background includes SD packs). The separate Face app is
deleted. Micro-tuning lives in Settings > Customize & Display
submenus: Customize shortcut, Face alignment (pick face, live
preview, offset X/Y, scale, tint, saved per face), Phrases
(cheer on/off, about 5/15/30 min, show one now, night-sync
label), Delete SD face, and Display. No duplicate selection
door in Settings.

Settings becomes a two-layer menu: home lists four groups with
summaries (Muse & Connection / Customize & Display / Device /
System), each group page scrolls independently, Back returns to
group/home, and pager swipe applies on the home layer only.


### beta.11 Customize grids, Settings text, Electric Mouse eyes, spoken replies

Customize is full-width: the companion ("with you") preview pane
is removed. Character / Face / Background are two-column
thumbnail grids again (thumbnail, name, check on the one on
Home, SD tag, drag-scroll; single tap highlights, double-tap
applies, or tap Use; apply stays in the grid so the check move
is visible). Customize top level is three icon rows.

Settings text audit: shorter group/row labels (Connection /
Customize / Device / System), the Customize shortcut is a plain
icon button with no summary text, long buttons/notes tightened,
row values no longer squeeze labels into dots.

Electric Mouse face: bigger Q-proportion eyes (about d13 mm vs
physical cheeks d20 mm, ratio 1.5), wide apart and up/out,
w mouth kept, physical cheeks still screen-drawn none.

Spoken replies correction: the gadget has no built-in TTS and
received no reply audio through beta.10; SPEAKING was silence
frames pacing the reply caption (board-verified beta.10:
caption + SPEAKING, chirp audible, no voice at volume 50).
beta.11 adds `audio.play_url {url, caption}` over the Wi-Fi
Noise channel: Muse synthesizes the reply, hosts the MP3 at an
https URL, and calls it; the gadget downloads it whole (https
only, redirects stay https, max 4 MiB / 180 s played), decodes
with minimp3, resamples to 16 kHz mono, and plays at gadget
volume (speaker-off = silent caption) with SPEAKING + caption
and mouth level. Push-to-talk and alarm/timer stop it; a newer
clip supersedes; refused while ringing or recording. The voice
pipeline's silence pacing yields while a clip speaks so speech
is not chopped. `device.guide` teaches the route; never claim
spoken unless the call reports played. Board check owed:
end-to-end audibility, caption/mouth, barge-in and alarm stop.

### beta.12 spoken replies without hosting (audio.play_data)

beta.11 `audio.play_url` works (board-verified 2026-12-21) but
Muse must host each reply MP3; Muse built-in storage requires
an approval card per upload with no standing approval, so every
spoken reply costs a tap. beta.12 adds `audio.play_data`: the
clip itself travels over the existing Wi-Fi Noise command
channel — no hosting, no public link, no upload card.

Compression: Muse compresses TTS output to mono 16 kHz MP3
24 kbps, metadata stripped. Measured: a 2.36 s reply goes from
59,108 B to 7,569 B (2 chunks); a 10 s reply is about 30 KB
(7 chunks). Same minimp3 decoder, no new codec.

Protocol: `begin {id, total, caption?}` -> `chunk {id, seq,
data}` (base64, max 6144 chars = 4608 raw bytes, per-chunk ack
`{next}`, strict sequence, duplicate of last seq acked
idempotently, other seq errors `bad_seq`) -> `end {id}` async
with the play_url result shape (played/stopped/superseded,
played_ms). Assembly cap 128 KiB in PSRAM (OOM gate: begin is
refused while a clip is playing/queued, so assembly never stacks
on playback), expires 120 s after the last chunk and is reaped
by a periodic timer; a new begin supersedes an unfinished
assembly; `audio.play_url` start clears any assembly;
`cancel {id}` drops it. Playback reuses the play_url player:
SPEAKING + caption + mouth level, volume/mute respected,
push-to-talk/alarm stop, supersede, silence pacing yields.
`audio.play_url` remains as fallback; `device.guide` teaches
play_data as the preferred route. Board checks owed: full-size
chunk ack over the relay, 24 kbps intelligibility, PTT stop,
long reply chunk count.

### beta.13 rigid bones, oneshot replies, Ana sway, cute idle

Rigid ear/tail bones for SD characters: new skippable .mchar
TLV 0x8004 RIGID_BONES (<=4 bones). A bone selects pixels out
of the existing rest mask (mask values unchanged, still <=5)
by mask+side+bbox and moves them as one rigid piece about its
own pivot (parent root/pelvis/chest/head, gain, max angle, z
-1/0/+1 behind/inline/over body). Ears sway independently; a
tail painted M_BODY no longer shears with the spine bands and
can sit behind the body. Old firmware skips 0x8004 and renders
the exact legacy figure; unknown TLV version/count or malformed
bones fall back/dropped, never reject the character. Exporter:
`--rigid-bones bones.json`. No new heap allocation, +1,920 B
static PSRAM. Flag: the firmware selector (mask+side+bbox)
cannot yet reproduce the host cut-curve tail split exactly, so
a Pikachu rigid .mchar is not yet end-to-end.

audio.play_data oneshot: clips up to 8192 bytes compressed
(~2.7 s at 24 kbps, most one-sentence replies) ride ONE invoke
{action:"oneshot", data, caption} instead of begin/chunk/end,
saving agent round-trip latency per saved invoke. Larger clips
keep begin/chunk/end (128 KiB cap). Same busy/OOM rules:
refused while a clip plays/queues, stops on push-to-talk/alarm,
returns played_ms. One 8 KiB PSRAM buffer, freed on every path.

Ana speaking (Lin, 2026-12-21): no in-place shake. Voice
SPEAKING drops the level-driven bob / fast arm wave / foot step
for a slow left/right sway (~4.5 s period, feet planted); the
face-framework mouth floors at 0.30 open. Onboarding Ana drops
the per-tap hop/wiggle for the same slow sway with four life
sprite frames (mouth soft/open, blink, gaze), peek glance +
blink, tiptoe breathing, greeting stretch + settle blink, and
a ~12 s waiting loop (breathing, blinking, gaze at bubble with
head tilt, small stretch/yawn).

Cute home idle actions (Lin, 2026-12-21): six generic actions
join the Rig2 home cycle (gaze wander with slow/double blink,
breathing tiptoe, curious head tilt, overhead stretch, yawn
with paw to mouth, tap wiggle), interleaved with the dance
inserts. Every action enters/leaves at the same centre anchor
with 0.6 s pose blends, no teleport; tapping her on Home blends
into the wiggle reaction where she stands. Characters without
parametric face capability keep their baked face; legacy poses
render byte-identical.

OOM/memory/perf gate (mandatory before every publish, Lin
2026-12-21): evidence PASS-WITH-BOARD-PENDING against the
beta.10 baseline (PSRAM free 572,932 B); static PSRAM delta
rigid 1,920 B + Ana life frames 104,832 B, oneshot transient
8 KiB, no per-frame allocation. Board checks owed: OTA
beta.12->beta.13 sticks, health PSRAM, rigid wag/z-order, same
card legacy on beta.12, full-size 8 KiB oneshot played_ms, Ana
sway/mouth and cute action feel on device.
