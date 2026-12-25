# UI and first-boot wizard

Status: onboarding hub in v1.6.2-beta.19 (board check owed); shipped in v1.5; ghost2 display work and wave-as-first
Home action shipped in v1.5.2 (2026-12-19). Wizard + tabs verified
in the Step 0d hardware gate; introduction power-cycle, ghost2
settled-vs-motion, and wave board checks owed. Trial
(shipped v1.6.1, board check owed): 5-tile pager with
resident Clock page (R6) and background-picker double-tap UX
([sd-backgrounds.md](sd-backgrounds.md)); not in v1.6.0.

## Requirements

- R1. Tiles: Home, Apps, Music, Settings (Radio lives in Apps).
  Superseded by R6 in the 2026-12-19 trial. Current beta
  Settings is two-layer — groups Connection / Customize /
  Device / System (see R3 note); character/background/face
  selection lives in the Customize app (Apps → Customize, or
  Settings → Customize → Customize), **not** in a
  Settings → Character/Background page. Wi-Fi, Muse/token
  status, Setup guide, Teach Muse and File transfer are
  under Connection; Display under Customize; Sound/Sleep/
  Time/Battery under Device; Update and Add-ons under System.
- R2. Onboarding (beta.19, Animal-Crossing-style): Ana entrance
  (peek/tiptoe/bounce, cream bubble top-right clear of Ana, name
  tag) with Start setup / Later live during the entrance, then a
  checklist hub — Token → Pair+Wi-Fi → Talk test → Character —
  with live stamps (token present / paired **and** Wi-Fi connected,
  never wifi_saved alone / any Muse reply received / character
  chosen). Token first via hotspot QR → Setup Muse Token (or SD
  token.txt pre-stamps); hotspot stops before app pairing (pairing
  auto-connects Wi-Fi); manual Wi-Fi only as a fallback inside the
  Pair step, returning to the hub. Talk test arms BOOT in-hub
  (pairing-confirm still wins). Finale "All done! This is your
  house now." Markers are separate NVS bits: `intro_seen`,
  `onboard_done`, `talk_done`, `char_chosen`, `onboard_later`;
  `wifi_setup_done=1` seeds intro_seen+onboard_done so OTA never
  replays the entrance for the installed base. Later = intro seen,
  incomplete, Home `Setup n/4` badge (tap resumes at first missing
  row, peek only, never full entrance); power loss without Later
  resumes at the hub. Settings → Connection → Setup guide opens
  the hub directly (stamped when done) with Replay welcome.
  Settings/menu reset and BOOT-hold reset clear onboarding markers
  (full entrance returns); BLE/server unpair do not. Fastest setup
  unchanged: a computer joins the hotspot and enters token + Wi-Fi,
  then the phone Muse pairs (no Bluetooth setup of a tokenless
  gadget).
- R3. BOOT button: push-to-talk; in an app it exits. **Holding
  BOOT ≥5 s resets setup with no confirmation**
  (`button.c` LONG_PRESS_MS=5000 → reset funnel) whenever the
  press was not claimed by push-to-talk (unpaired/not ready,
  audio unavailable); a claimed press held to talk does not
  reset. The two-tap Settings → Connection → Muse → Reset
  pairing entry and app unpair run the same reset. User
  guidance everywhere: if the screen does not show it
  listening, let go — never hold BOOT to wake/retry. Reset
  semantics: token-and-pairing.md I4.
- R4. Attention-grabbing behaviours off by default; errors say
  plainly what went wrong and what to do, with a self-serve
  escape.
- R5. First visible Home idle action is WAVE (~4 s greeting,
  native dance move, then the normal idle cycle; epoch is the
  first visible idle frame, not uptime). WAVE is a greeting, not
  part of the Taiko rotation.
- R6. Shipped v1.6.1 (2026-12-19 trial): pager order is Clock |
  Home | Apps | Music | Settings (5 tiles/dots); boot lands on
  Home, and swiping right from Home reaches the resident Clock
  page. That page is a pager tile, not the Clock app: it renders
  the real Clock face (big time/seconds/AM-PM/date, selected
  background, pacing avatar, ~15 fps), has no Exit (swipe back),
  and tapping it opens the Clock app menu. See
  [clock-and-timer.md](clock-and-timer.md) R8. The background
  picker takes the character picker's double-tap UX (see
  [sd-backgrounds.md](sd-backgrounds.md)).

## Night1 trial 2026-12-20 (Display page + night mode; shipped v1.6.1, board check owed)

Settings gains a Display page (brightness slider moved off Sound):
user brightness 10-100% with live preview while dragging (preview
shows the effective level, night dim included), a Night mode
switch, and a Now status row (effective % + night/day/no-clock).
Settings home Display row shows the effective % (plus "night"
while dimmed). Night mode (Lin, 2026-12-20): when on, 22:00-07:00
local time (picked timezone, DST via TZ rule) the backlight runs
at half the user brightness, rounded, floor 5%; daytime restores
the user value. Transitions fade at ~40%/s (boundary, toggle,
timezone/manual/NTP changes all flow through the same per-frame
effective-brightness computation in muse_ui update_sleep);
slider preview and wake-from-sleep (touch/button/alarm) apply
immediately at the effective level; sleep is still 0. An unset
clock never dims (restored/manual/NTP times count as set);
maintenance boot never dims (clock/TZ not loaded, update status
stays readable); a normal night boot starts dimmed. Persisted in
NVS (`night_mode`, default off); pure window/floor/fade math in
muse_night.c, host-tested (tests/test_night_mode.py: boundaries,
midnight wrap, floor, unset/disabled, fade). unit.get_config
reports night_mode/effective_brightness/night_active;
unit.configure accepts night_mode bool. Board check owed: Display
page on device, 22:00/07:00 fade, alarm wake at night dim,
maintenance splash full brightness.

## Bubble1 trial 2026-12-20 (dialogue bubble + character anchor; not shipped)

Lin: captions should be a real dialogue bubble, but the subtitle
must not get bigger and logic must stay simple. On 320x240-class
compact screens (ES3C28P/CoreS3) the caption band becomes one fixed
bubble: x 40..308, y 33..63, warm off-white, dark text, stepped
pixel tail at x 80 (no transform layer, per I6), 1px warm-grey outline. Same unscii_8
font size, same 16x2 reply paging, same stage texts, same voice
state machine; inner width 250 px fits 31 chars so stage/error
captions do not truncate, longer single lines dot-truncate as
before. For stability the bubble never resizes or moves between
pages, and the character runs (550 ms smoothstep travel + 3 px
bob, reversible mid-run from its current position) to a fixed
left anchor (centre x 72) while any caption is up — listening
transcript, sending, waiting, speaking pages, speaker-off
reading (same caption path on these boards), error/status
captions — then runs back to centre when the caption clears; the bubble reveals as the character nears the anchor (immediately if already there, e.g. barge-in), so the tail never points at empty space. One-line pages are vertically centred in the two-line bubble.
Caption changes within a turn and barge-in keep the character at
the anchor (no per-page jitter). Other layouts (round/full,
small/tall) keep the previous caption band/reply page. Known
pre-existing limit, unchanged: CJK captions render as `?` rows
(unscii_8 has no CJK glyphs; muse_text_to_ascii). Board checks
owed: run-over feel/ghosting in motion, tail vs ears/antenna per
character, boot WAKING UP caption run, sleep/alarm/app
interruption mid-turn, swipe away and back mid-reply.

## Bubble2 / v1.6.2-beta.1 2026-12-20 (user vs character bubble; beta prerelease)

Lin: keep the recognised question visible (it confirms what Muse
heard), but distinguish whose words they are. The bubble gains an
explicit owner set by the producer
(`muse_state_set_caption_user`), never sniffed from caption text
in the UI (listening errors and quote-led replies misattribute
that way). User owner = live transcript while listening + final
heard question (quoted): pale green fill, deep-green outline,
stepped tail dropping at the right (x 272, toward the viewer), no
tail to the character. Character/system owner = stage text
(LISTENING/SENDING/WAITING), errors, and the speaking reply:
bubble1 warm white, tail to the character. Owner sequence within
a turn is monotonic (white stage -> green question -> white
character): SENDING never overwrites a transcript already up, the
heard question holds >=600 ms before WAITING replaces it, late
HEARD after SENT/reply is ignored, and a saved note's words never
take the user bubble. A long question shows its tail window
(last ~28 chars, leading `...`), not dot-truncated beginning.
Idle/system captions auto-clear after 5 s (audio-unavailable
exempt) so the character is not pinned at the left anchor.
Geometry, font, 16x2 paging, voice state machine unchanged from
bubble1. Published as beta prerelease v1.6.2-beta.1 on Lin's go
2026-12-20 (embedded 1.6.2-beta.1, tokenless, one *-ota.bin +
segmented zip; stable devices never see it). Board
checks owed: owner flips in a real turn, barge-in, long question
tail, night green readability, idle caption clear + run back.

## Bubble glitch / volume / Teach QR / v1.6.2-beta.3 2026-12-20 (folded into beta.5)

Board report on beta.2 (Bangboo + Random Impact SD background,
SPEAKING): the background showed a vertical seam and vertical
misalignment, the character bubble looked blue, and no voice was
heard at volume 20. Root causes: (1) run-to-anchor translated the
whole 320 px canvas and the in-canvas background sampling did not
compensate, so the background moved with the character and tore
against the static layer at the canvas edge; fix compensates the
background offset by the canvas translation (simulated 55,680 px
misaligned -> 0), so only the character moves. (2) Warm-white
bubble fill channel-swapped on the BGR panel to pale blue; fill is
now neutral white/grey, swap-invariant. (3) Reply audio was
streaming (SPEAKING fires on the first audio chunk) but slider 20
passed straight to the codec at about -40 dB, inaudible in the
house shell; slider 1-100 now maps to codec 38-100 (20 -> 50,
about +15 dB), 0 still mutes, and audio write failures log
speaker/volume. Settings gains a "Teach Muse" page
(Settings → Connection → Teach Muse) with a QR to the
website Teach section, the single entry for user and Muse;
both point Muse at the public operating skill
`skill/marketplace_muse_house/SKILL.md` in this repo.
PSRAM during speaking (~273 KB free) is TLS/audio buffers in use;
idle recheck ~758 KB free, no leak evidence. Beta.3 was a
candidate only; its fixes ship in beta.5. Board checks owed:
seam-free speaking on SD background, white bubble, volume 20
audible, QR scan, PSRAM health.

## Bubble size / v1.6.2-beta.4 candidate 2026-12-20 (bigger page; superseded by beta.5, not published)

Lin: the bubble should be bigger -- too few characters shown,
paging too frequent. Font size unchanged. Options simulated at
native 320x240 with real Ana/Bangboo frames on Random Impact:
A 16x2 current, B 30x3 same width, C 30x4, D 34x3 wider (x16).
UX reviewer chose B: same x/width/top (40..308, y33), height
30 -> 41 px (bottom y74, tail clear of face; Ana ears clear,
Bangboo antenna tips just touch). C (bottom y85) clips ears/head
top; D is wall-to-wall banner for one page saved. The bubble was
already wide enough for ~31 unscii_8 chars, so the page grows
16x2 -> 30x3 mostly by using existing width. Pages overlap by a
line, so a turn advances ~60 chars instead of ~16: a 240-char
reply goes 17 -> 5 pages, 480 chars 34 -> 9 (about 3.5x fewer
turns). Multi-line pages left-align at a fixed inset and
top-anchor (eye start never moves); one-line stage/user messages
stay centred. Page turn is delayed until speech is ~3/4 through
the last line, so a 30-char line does not vanish as it starts
being spoken. Long user questions wrap over up to three lines
showing a ~87-char tail window. Speaker-off reading uses the
same bubble/page. Chinese captions still render as `?` (font
coverage, unchanged). Board checks owed: ear/antenna clearance
per character, left-align feel, page-turn timing vs audio,
night user-bubble hue, PSRAM health.

## Invariants

- I1. Wizard must never trap the UI invisibly: layout before
  tile jump, deferred one-shot timer, tick gates on active tile
  not scroll position. Origin: fresh-board wizard showed animated
  face, no swipe, dots hidden — every new unit would hit it.
- I2. Tiles/pages are opaque black; no floating shadow rectangle
  over QR/face. Origin: rectangular shadow overlay reports;
  conditional transparency survived one fix round.
- I3. Touch mapping: driver applies mirrors before swap_xy
  (swap_xy=1 with mirror settings as coded in the board file);
  tuning threshold 40 / rate 20 — hard-coded 128/14 needed repeat
  taps. Origin: mis-mapped touch + repeat-tap reports.
- I4. Character grid: scrolling never selects (see
  [sd-characters.md](sd-characters.md) I3); selected vs
  highlighted are visually distinct and survive ticks/scroll.
- I5. A setup page always terminates in success or a failure
  reason with retry — never hangs silently (see
  [wifi-setup.md](wifi-setup.md) I1).
- I6. Ghost2 display path (v1.5.2): full-height 240-line double
  buffer (no 120-line boundary through the character/bubble),
  no LVGL transform layers on wizard/Home (they re-rendered in
  PSRAM and mixed phases), and a scoped settle repaint ~350 ms
  after motion stops. Origin: setup-guidance and Home residual
  ghosting reported 2026-12-17/18 — ILI9341 ~70 Hz scan vs a
  30.7 ms full-screen SPI flush with no TE sync tears in motion;
  ghost2 makes the settled frame clean (harness 0 px diff) but
  cannot fully eliminate motion tearing without TE/faster SPI.
  Do not reintroduce partial-height buffers or transform layers
  on these screens to save RAM.

## Tests

| Invariant | Test |
|---|---|
| I1, I2 | Source-contract: `firmware/sdk-overlay/esp32/tests/test_wizard_first_boot_contract.py` (deferred jump, layout-before-set-tile, active-tile gating, flush-black tiles/pages, hidden empty caption). Run: `python3 -m unittest discover -s firmware/sdk-overlay/esp32/tests -p 'test_*.py'`. |
| I1, R2 | HARDWARE-GATED — fresh NVS boot: wizard visible + swipeable, skips remembered, re-run from Settings, paired+Wi-Fi unit shows no wizard. |
| I3, I4 | HARDWARE-GATED — tap accuracy at screen corners, single-tap responsiveness, grid scroll vs double-tap select. |
| R3, R4 | HARDWARE-GATED — BOOT on each tile; error captions plain + actionable. |
| I6, R5 | Host harness: settled frame 0 px diff. HARDWARE-GATED — wizard/Home settled-clean vs motion-only tearing; wave is first Home action after boot. |
| R6 | HARDWARE-GATED (trial) — boot lands on Home with 5 dots; swipe right to resident Clock and back; swipe-vs-tap discrimination on the Clock tile (a swipe must not open the menu, a tap must); wizard jump still lands correctly with the shifted pager; background-picker double-tap (see sd-backgrounds). |

## Bubble right column / v1.6.2-beta.5 2026-12-20 (beta prerelease)

Lin: the bubble need not sit on top; it can be on the right.
Variants simulated at native 320x240 (real Ana/Bangboo frames,
Random Impact) against beta4 top 30x3 (268x41, 90 chars/page,
~60 advance, 480-char reply 9 pages): right 20x5 / 20x6 / 18x8 /
22x6 (x120) / 20x7 (x136..312, y33..118, 176x85, 140 chars/page,
~120 advance, 480 chars 5 pages, 240 chars 3 pages). Independent
UX review chose right 20x7, not close: character bbox max x110
clears x136 by 26 px at rest (top bubble overlapped Ana ears /
Bangboo antennae 2-6 px); motion-frame census Ana max x111,
Bangboo max x127 (extreme frame, tail tip may brush). 22-wide
rejected: only 10 px rest clearance, motion/SD characters collide.
18x8 rejected: worst line breaks, 20% screen. Cost of 20-char
lines: mid-phrase breaks more often; bubble covers 19.5% of the
screen (background decoration, not the character). Fixes applied
with the move: character tail larger, left-pointing at head height
(y88); user tail larger, bottom toward viewer, never left; state
label left-aligned above the bubble (y20, 4 px clear) while it is
up, centred again after; paged speaking fixed full height, stage/
short captions shrink to wrapped line count (stage text wraps
instead of dot-truncating: NOTE SENT - WAITING FOR MUSE = 2
lines); user question wraps 20 cols up to 6 lines tail window.
Speaker-off dwell already proportional (14 chars/s reading pace,
~8.6 s per page advance). Night dim is backlight-wide, all bubble
owners dim together; green-at-night simulated readable. Board
checks owed: tail vs motion/SD characters, status label on light
backgrounds, shrink transitions, ASR partial rewrap feel, night
green, PSRAM health.
Published as beta prerelease v1.6.2-beta.5 on Lin's go
2026-12-20 (embedded 1.6.2-beta.5, tokenless, one *-ota.bin +
segmented zip; stable devices never see it), including the
beta.3 glitch/volume/Teach-QR fixes above.

## Face-only mode / v1.6.2-beta.6 2026-12-20 (beta prerelease)

Opt-in parametric face-only Home (`.mface`, see
[face-only.md](face-only.md)): full-screen face, no body or
background, for printed shells whose window provides the
character. Three built-in presets (Electric Mouse shell_mascot
calibrated for the 60x45 mm window with physical cheek discs,
Mascot, Terminal); SD `/faces/*.mface` max 8; remote
`file.put_url kind:"face"` hot-load/select. Legacy character
Home unchanged unless a face is selected; picking a character
leaves face mode. Voice expressions idle/blink/listening/
thinking/speaking (mouth from audio level)/happy/sleep/error;
idle autopilot off. The beta.5 right-column bubble shows with
no run-left; the face shifts left/down and shrinks 18% while
it is up so eyes/mouth clear it, shell-cheek alignment pauses.
Character picker gains Face cards (single-tap highlight,
double-tap select); Apps gains Face (beta) management app:
list, expression preview, select, per-face alignment
offset/scale/tint in NVS, delete SD face with confirm, red
Exit + BOOT, drag scroll (seventh app: Apps grid scrolls).
Board checks owed: shell alignment photo + tint, speaking
bubble shift, picker in/out, Face app calibration/delete,
SD/put_url, PSRAM in face mode (preview buffer 38,400 B
resident from app build + ~2.5 KB BSS), OTA no rollback,
alarm overlay. Published as beta prerelease v1.6.2-beta.6 on
Lin's go 2026-12-20 (embedded 1.6.2-beta.6, tokenless, one
*-ota.bin + segmented zip; stable devices never see it),
stacked on beta.5.

## Bubble v2 / v1.6.2-beta.20 2026-12-24 (character speech bubble)

Lin: the onboarding Animal-Crossing bubble (cream, brown text,
orange name tag) is better than the system bubble; replace it in
the other character-speech scenes. Caption owner is now explicit
three-way (`MUSE_CAPTION_SYSTEM / USER / CHARACTER`, producer-set,
never sniffed from text):

- **Character speech** (`muse_state_set_caption_character`): cream
  `0xfff6e8`, brown `0x5c4028`, tan edge, radius 14, orange name
  tag pill inside the bubble top (the state label owns the row
  above the bubble, so the tag does not overlap the border).
  Bubble grows 16 px for the tag row; geometry, paging and tails
  otherwise unchanged, tails recolor to match. Name resolves in
  the UI when the producer passes NULL: face name in face mode,
  character name otherwise. Scenes: encouragement phrases,
  boot greeting ("Hi there!"), goodbye, alarm/timer complete
  ("Alarm done!" / "Time's up!" on dismiss), Store install
  success (celebration on Home after Store exit; the Store status
  line stays system-styled). Character captions auto-clear after
  8 s of Home visibility (countdown pauses off-Home so the Store
  celebration is not eaten while still in the Store).
- **System / error / Settings / OTA / long voice reply**: old
  white bubble unchanged (information density, warning weight).
- **User question**: pale green unchanged.

Flags: cream on the BGR panel still needs the beta.19 board check
(cream rendered blue in the bubble1 era; wizard uses the same
value). Typewriter effect not carried over (ghost-risk, as
beta.19). Board checks: cheer/greeting/complete/store bubbles on
device, name tag per face/character, occlusion vs ears/eyes,
voice reply still white, user question still green.

## Bubble Customize presets / v1.6.2-beta.21 2026-12-24

Lin: dialogue bubbles should be customizable like character /
face / background. Customize gains a fourth entry, **Bubble**
(top menu rows shrink 56 -> 42 px so four rows fit 240), opening
the same two-column thumbnail grid: each card's thumbnail is the
bubble itself (body radius, name-tag pill, text bars in preset
colours), single tap highlights, double-tap or Use applies and
stays in the grid, check badge on the active preset. Persisted
in NVS (`bubble` u8, default AC Cream; out-of-range resets to
AC). Presets (`muse_bubble.h`):

- **AC Cream** (default, beta.20 look): cream/brown/orange tag.
- **Classic**: white, green edge + green tag, radius 10.
- **Terminal**: near-black green, green text, radius 4.
- **Pastel**: pink, radius 16.
- **Night**: dark slate, light text, purple tag.
- **Follow character**: resolved per speaker at caption time --
  Bangboo warm grey + lime tag, Electric Mouse yellow + red tag,
  Terminal face -> Terminal, Little Girl -> Pastel, everyone
  else (incl. SD characters/faces, no pack colours yet) -> AC
  Cream. Swapping character/face re-skins speech automatically.

Scope is character speech only: system/error/Settings/OTA/long
voice replies keep the white bubble and the user question keeps
pale green under every preset. Tag text is dark on bright tags
(white on beta.20's orange pill was ~2:1 at 8 px). A preset
change applies from the next character caption (restyle happens
on caption apply, no live repaint of a bubble already up). SD
bubble packs (JSON colours via Muse push) are future work; the
preset table is the seam they would plug into.

Board checks: OTA beta.20->21 sticks; Customize top four rows
no clipping, Exit clear; each preset card thumbnail/name/check;
apply each preset and trigger cheer/greeting, colours + tag
readable on the BGR panel (cream check still owed from
beta.19/20); Follow with Bangboo/Electric Mouse/Terminal/
Little Girl; voice reply still white, user question green,
error white under a dark preset; preset survives reboot and
OTA; PSRAM health; OTA check after a character bubble.

## Clean face conversation / v1.6.2-beta.22 2026-12-24

Lin: in face state, talking to Muse does not need the UI info
shown. The beta.7 clean face (idle: clock, status row,
state/name, page dots, button icons, speaker, ring/bar, meter
and Setup badge hidden; face + dialogue bubble only) now holds
through the whole voice conversation -- listening, thinking and
speaking show only the face and the bubble caption, whose stage
text (`LISTENING 2.3s`, the recognised question, the reply page)
and the face expression already say what is happening. A
conversation starts clean even if a tap reveal or the
enter-face brief reveal is still open (cleared on the listening
transition); a tap during the turn still reveals the chrome for
10 s. Exceptions restore it: boot, error, powering down, a
ringing alarm/timer, the pairing card, low battery (<=15%, not
charging). Character mode is unchanged. The decision is a pure
predicate (`muse_face_clean.h`, host-tested table); the meter
and answer-layout repaints, which run after the clean apply,
are gated so they cannot unhide chrome mid-turn.

Board checks: OTA beta.21->22 sticks; face-mode PTT turn shows
no clock/status/state/dots/icons/speaker/bar from listening
through speaking, bubble + face only; tap mid-turn reveals,
next turn starts clean again; error and low battery restore
chrome; character-mode turn unchanged; PSRAM health; OTA check
after a conversation.

Display toggle (same beta): Customize top gains a segmented
**Display: Face | Character** row -- tap switches Home display
instantly, both selections kept (persisted `disp_face` u8,
absent = face), instead of entering a grid just to flip mode.
Picking a character flips Display to Character and keeps the
face (re-snapshotting its record so boot does not supersede
it); picking a face flips to Face; remote `face: null` flips
to Character. Toggling to Face with no face ever picked
selects the first built-in. Character mode keeps its info
chrome during conversation; only face mode is clean. Menu rows
shrink to 33 px so toggle + four rows fit 240. Board checks:
toggle both ways restores same face/character, survives reboot
and OTA, remote flip repaints the segments.
