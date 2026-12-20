# UI and first-boot wizard

Status: shipped in v1.5; ghost2 display work and wave-as-first
Home action shipped in v1.5.2 (2026-12-19). Wizard + tabs verified
in the Step 0d hardware gate; introduction power-cycle, ghost2
settled-vs-motion, and wave board checks owed. Trial
(shipped v1.6.1, board check owed): 5-tile pager with
resident Clock page (R6) and background-picker double-tap UX
([sd-backgrounds.md](sd-backgrounds.md)); not in v1.6.0.

## Requirements

- R1. Tiles: Home, Apps, Music, Settings (Radio lives in Apps).
  Superseded by R6 in the 2026-12-19 trial.
  Settings holds Character picker, Background picker, Wi-Fi,
  Muse/token status, Software update, Setup guide re-run, reset.
- R2. First-boot wizard starts with Ana Bear's introduction
  (Welcome lines); the introduction **reappears after a power-cycle
  until Skip or completion**. Then token → Muse pairing (pairing
  auto-connects Wi-Fi) → manual Wi-Fi only if there is no pairing →
  character choice. Fastest setup: a computer joins the hotspot and
  enters token + Wi-Fi, then the phone Muse pairs (no Bluetooth
  setup of a tokenless gadget). Each step skippable/auto-skipped;
  one done-marker; re-runnable from Settings; factory reset
  clears it.
- R3. BOOT button: push-to-talk on Home; on Settings/Radio tiles
  returns to face without recording. Reset is a two-tap Settings
  entry, not a button hold.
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
