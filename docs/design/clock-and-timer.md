# Clock and Timer

Status: shipped in v1.5 (Clock app in Apps; time also on Home).
Alarm clock + remote alarm/timer + alarm volume and ring
auto-open + ring party shipped in v1.6.0 (2026-12-19), board
check owed. Timer TIME UP danmaku shipped in v1.5.2.
Board checks owed: NTP sync, timer alarm, guest cameos, ring
auto-open/party. Shipped v1.6.1 (2026-12-19 trial, board check
owed): resident Clock pager page + menu without a CLOCK entry
(R8); not in v1.6.0.

## Requirements

- R1. Home shows the current time top-left, over any home
  background (built-in or SD pack); background artwork keeps that
  corner calm (see [sd-backgrounds.md](sd-backgrounds.md)).
- R2. The Clock app has Clock and Timer modes. The selected avatar
  paces beside the centred time display, on the selected home
  background (floor at the avatar's feet, synced with Home).
  Superseded by R8 in the 2026-12-19 trial.
- R3. Time sources: manual set, timezone selection, and NTP. The
  first Wi-Fi connection each boot auto-syncs NTP; manual/TZ
  settings persist in NVS. Clock settings live off the main Clock
  page.
- R4. The timer alarm fires even if the Clock app is closed
  (background tick), with avatar cameos around the alarm
  (Timer cameos ~30 s in v1.4+).
- R6. Alarm clock: one wall-clock alarm (once or daily, persisted
  in NVS), set in Clock > Alarm (keypad, on/off, once/daily) or
  remotely via `unit.alarm`; countdown via Clock > Timer or
  `unit.timer`. Both live in the `muse_alarm` background service
  (250 ms tick), so they fire app-closed/asleep and wake the
  screen. Ringing beeps at Settings > Sound > Alarm volume
  (default 80%, 0 = silent/visual), independent of voice volume
  and of the speaker-off voice mute; tap in Clock or remote
  dismiss stops it (auto-stop 60 s alarm / 30 s timer).
- R5. Guest cameos: another character briefly visits the Clock
  scene. Cameo/alarm avatars render without a white sticker
  outline or white shadow on any theme; the floor shadow is the
  theme colour darkened (v1.5 fix).
- R7. Ring auto-open + party (2026-12-19): when the alarm or
  timer rings, Clock auto-opens from any state — app closed,
  another app/game open, or screen asleep — so ALARM! / TIME
  UP! with tap-to-stop is what the user sees; the screen wakes
  and stays awake for the ring, the app hint is suppressed
  while ringing, and idle autopilot does not start. Exactly
  one auto-open per ring episode: Exit/BOOT/minimize while it
  still rings does not bounce back in (ringing continues;
  reopening Clock or remote dismiss stops it). Interrupting a
  game closes it — one app at a time, the alarm wins. Tap
  anywhere dismisses, landing on the Alarm page (alarm) or
  Timer page (timer). While ringing, the main avatar holds
  centre and up to 4 other distinct characters (built-in or
  SD, never the main one) hop in staggered from the edges and
  bounce in a row beside it (ring party); guest sprite buffers
  are lazy PSRAM, freed when the ring ends or the app closes.
  TIME UP also carries the danmaku particle/fountain layer
  behind text and avatars (v1.5.2, [apps.md](apps.md) R14).
- R8. Shipped v1.6.1 (2026-12-19 trial): the Clock face moves out
  of the app onto a resident pager page left of Home
  ([ui-and-wizard.md](ui-and-wizard.md) R6) — big
  time/seconds/AM-PM/date on the selected background with the
  pacing avatar (floor at its feet, synced with Home), ~15 fps,
  no Exit (swipe back to Home); tapping the page opens the
  Clock app menu. `MODE_CLOCK` (the face) exists only on that
  resident page. The app menu drops its CLOCK entry: Timer /
  Alarm / Setting only (rows y54/110/166, height 44; title
  CLOCK with the current time top-right). The Apps-grid Clock
  card opens the same menu. Ring auto-open is unchanged (R7):
  tap dismiss still lands on Alarm (alarm) or Timer (timer).

## Invariants

- I1. A closed app must not silently drop a running timer.
  Origin: R4 — a timer that only fires while its page is open is
  a trap.
- I2. No white halo/outline around composited avatars on any
  background. Origin: Clock halo caught on board, fixed v1.5.
- I3. NTP sync never blocks boot or the UI; failure leaves the
  last known/manual time and is not an error state.

## Tests

- HARDWARE-GATED: set manual time + timezone, reboot, confirm
  persistence; join Wi-Fi, confirm NTP auto-sync on first
  connection; start a short timer, close the app, confirm the
  alarm fires; watch a guest cameo on light and dark backgrounds
  for halo/outline; ring from asleep / another app / a game and
  confirm Clock auto-opens with the party, Exit mid-ring does
  not bounce back, and tap dismiss lands on Alarm/Timer.
- HARDWARE-GATED (trial R8): swipe right from Home to the
  resident Clock face (time/seconds/AM-PM/date, selected
  background, pacing avatar, ~15 fps), swipe back (no Exit);
  tap opens the Timer/Alarm/Setting menu, as does the Apps
  card; swipe on the Clock tile does not open the menu;
  ring auto-open + tap-dismiss landing unchanged.

## Reminder labels (v1.6.2-beta.2 beta)

`unit.timer` start and `unit.alarm` set accept `label` (<=40
chars, printable ASCII sanitized; see voice-actions.md). Timer
label renders atop the Timer page (two wrapped lines) and under
TIME UP!; alarm label on the Alarm page (one line, ellipsized)
and under ALARM!, persisted in NVS (`alarm/label`). Timer label
clears on cancel/configure/new unlabeled start. Ring headline
moved up (y28) to fit label + TAP TO STOP above the avatar.
