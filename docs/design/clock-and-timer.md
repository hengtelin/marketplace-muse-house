# Clock and Timer

Status: shipped in v1.5 (Clock app in Apps; time also on Home).
Board checks owed: NTP sync, timer alarm, guest cameos.

## Requirements

- R1. Home shows the current time top-left, over any home
  background (built-in or SD pack); background artwork keeps that
  corner calm (see [sd-backgrounds.md](sd-backgrounds.md)).
- R2. The Clock app has Clock and Timer modes. The selected avatar
  paces beside the centred time display, on the selected home
  background (floor at the avatar's feet, synced with Home).
- R3. Time sources: manual set, timezone selection, and NTP. The
  first Wi-Fi connection each boot auto-syncs NTP; manual/TZ
  settings persist in NVS. Clock settings live off the main Clock
  page.
- R4. The timer alarm fires even if the Clock app is closed
  (background tick), with avatar cameos around the alarm
  (Timer cameos ~30 s in v1.4+).
- R5. Guest cameos: another character briefly visits the Clock
  scene. Cameo/alarm avatars render without a white sticker
  outline or white shadow on any theme; the floor shadow is the
  theme colour darkened (v1.5 fix).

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
  for halo/outline.
