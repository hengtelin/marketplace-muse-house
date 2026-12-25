# Apps framework

The Apps tile, its grid, and the split between core and apps.
Origin: Lin, 2026-12-15 — Radio left the top level for an Apps grid
(mockup v2), Mario and Raiden (雷霆战机) landed as full-screen games,
then Lin asked for the framework to be properly separated so it
scales: "让 app 和 core logic 分离这样比较 scalable".

## Architecture

```
core (never changes when an app is added)
  muse_apps.h          descriptor API (muse_app_desc_t) + core API
  muse_apps.c          grid, lifecycle, utility host + character pane,
                       full-screen overlay, Exit/BOOT, input routing,
                       best-score NVS persistence
  apps/muse_apps_registry.c   ordered card list (installed apps only)

apps (one descriptor file each; logic in its own module)
  apps/app_radio.c     -> muse_radio.c   (utility)
  apps/app_mario.c     -> muse_game.c    (full; pure, host-compilable)
  apps/app_raiden.c    -> muse_shmup.c   (full; pure, host-compilable)
  apps/app_taiko.c     -> muse_taiko.c   (full; SD song packs)
  apps/app_flappy.c    -> muse_flappy.c  (full)
  apps/app_clock.c     -> muse_clock.c   (utility; Timer/Alarm/
                                          Setting menu — trial R16;
                                          face is the resident
                                          Clock pager page)
```

The core includes no app header and names no app. An app includes
`muse_apps.h` and its own module header; it never touches tiles, the
grid, other apps, or NVS.

## Requirements

- R1. Tiles are Home / Apps / Music / Settings. Music stays top
  level (high frequency); everything else lives in Apps.
  Superseded by R16 in the 2026-12-19 trial.
- R2. The Apps grid is two columns of wide cards, single tap opens
  (badge left, name right — below-icon names were unreadable). Cards
  carry the app's own drawn icon (transparent over its colour
  badge; Radio set, Mario `?` block, Raiden ship), name, and a status
  sublabel only while running (Radio `LIVE`, a paused game
  `PAUSED`); no kind labels (`FULL` / `soon`). The descriptor
  owns its icon (`icon_img`); a text/LV_SYMBOL `icon` is the fallback.
- R3. One app at a time. Opening another closes the current one
  (its `on_close` runs). Reopening a paused app resumes it.
- R4. Utility apps open on the left stage (224px on 320px) with the
  character embedded on the right, idle-swaying; bottom tiles stay.
  Swiping away keeps the app open and its audio playing.
- R5. Games open full screen: the player IS the character, so no
  side pane and maximum lookahead. The app renders RGB565 into its
  own PSRAM framebuffer; the core displays it bottom-aligned, ticks
  it at ~30fps, and routes input (press / pressing / release /
  gesture, screen + framebuffer coords + screen side).
- R6. Every app screen has a visible red Exit button top right, so
  nobody needs to know where BOOT is. BOOT also exits. (Trial
  R16: the resident Clock pager page is not an app screen and
  has no Exit — swipe back; the Clock app menu keeps Exit.)
  An app may ask the core to close by returning true from
  `on_input`
  (in-panel EXIT on settlement pages).
- R7. Minimizing a full-screen app (swipe where the app allows it,
  or talk) pauses it: no tick, no render, state kept, card shows
  `PAUSED`. Utility apps are not paused by swiping.
- R8. Exit closes the screen; stopping background work is the app's
  `on_close` choice. Radio deliberately keeps playing (card shows
  `LIVE`); games stop steering input.
- R9. The core renders the selected character (44px sprite + 96px
  big sprite, magenta-keyed) on every open and hands it to
  `on_open`; apps copy/crop if they need another size (Raiden crops
  to 36px). Built-in and SD characters both work.
- R10. Best scores are core-owned persistence: a scored app declares
  up to two modes with NVS keys (namespace `games`) plus
  state/score/mode/best accessors. The core loads bests on open and,
  on the running→ended transition, saves a new record and flags it
  before the next render so the settlement page can show it.
- R11. Uninstalled/planned apps (Weather, Photos, Pomodoro,
  Reminder, Memo) are not listed; only installed apps appear on
  the grid. Installed as of v1.5: Radio, Mario, Raiden, Taiko,
  Flappy, Clock.
- R12. Games have a Persona-5-style home (PLAY / AUTO PILOT /
  INSTRUCTION) with hide-and-peek avatar guides; STAGES / ENDLESS
  modes where applicable. Autopilot scores are never recorded as
  best scores.
- R13. Idle autopilot: after a full idle cycle untouched (Rig2/SD
  286.4 s, SDF 238.4 s; Office background: its 60 s action loop),
  a random game runs muted on autopilot for 60 s with a
  hide/emerge enter-exit animation. The home underlay pauses while
  it runs (rendering both was laggy) and the hint is opaque and
  time-boxed.
- R14. Danmaku celebration layer (v1.5.2): DDR background action
  and Timer TIME UP draw hearts/notes/stars particles plus a
  sparkle fountain **behind** the figure and text (never over
  faces or PERFECT!/TIME UP). Density/speed are tuned so the
  character stays readable; see
  [clock-and-timer.md](clock-and-timer.md) for TIME UP.
- R15. Full-screen apps share one core-owned PSRAM framebuffer
  (v1.6.0, zeroed on open) instead of each owning one; only one
  app runs at a time (R3), so per-app buffers were pure resident
  cost. See [boot-and-memory.md](boot-and-memory.md) R5/I7.
- R17. Instruction page (beta.23, Lin 2026-12-25): every fresh
  open of a full-screen app/game (native FULL + Lua) first shows
  a How-to-play page (descriptor `.instructions` / manifest
  `instructions`, generic touch-zone fallback), tap to start,
  tick/input held, Exit visible. Resume, Home-idle autopilot
  and alarm auto-open skip it; utility menus skip it. Small-
  screen control rule: steering games use finger slide
  (`host.swipe()` for Lua), not screen-covering zone taps;
  tap is for flap/jump/hit games.
- R16. Shipped v1.6.1 (2026-12-19 trial, board check owed): pager
  order Clock | Home | Apps | Music | Settings (5 tiles/dots,
  boot lands on Home). The Clock tile is a resident page
  rendering the real Clock face (no Exit, swipe back); tapping
  it opens the Clock app menu (Timer/Alarm/Setting, no CLOCK
  entry — [clock-and-timer.md](clock-and-timer.md) R8). Clock
  stays an installed Apps card, opening the same menu; the
  resident page does not make it a second app instance.
- R18. Installed Lua apps (host_api v2 phase 1): the grid
  scan shows up to 16 installed Lua apps (older firmware:
  8), paging with the existing grid scroll; an installed
  app whose manifest `host_api` exceeds the firmware's
  supported version is skipped by the scan (files/`kv`
  untouched, reappears after re-upgrade), and the Store
  shows it as "Needs firmware update" with Install
  disabled. Lua input limits (single touch, no
  pinch/multitouch) and the host whitelist live in
  [lua-apps.md](lua-apps.md).

## Adding an app

1. Write the app logic as its own module (`muse_<name>.c/.h`).
   Framebuffer games should stay pure logic + RGB565 rendering with
   no LVGL/ESP deps, so a host simulation compiles the same file
   (Mario/Raiden pattern; previews then match the device, HUD
   included).
2. Write `apps/app_<name>.c`: a `const muse_app_desc_t muse_app_<name>`
   with metadata (stable `id`, name, sub, color, and its own drawn
   icon — add a drawing to `make_app_icons.py`, regenerate
   `apps/icons/icon_<name>.h`, set `.icon_img`), kind
   (`MUSE_APP_UTILITY` or `MUSE_APP_FULL`), flags, and callbacks:
   - utility: `build_util(stage, stage_w)` once, `ui_tick(visible)`;
     add `MUSE_APP_FLAG_BACKGROUND_TICK` only if it must tick while
     closed/another app is open.
   - full: shared framebuffer + `fb_w/fb_h/bg_color/hint/instructions`,
     `frame_tick(dt)`, `render(fb)`, `on_input(...)`; add
     `MUSE_APP_FLAG_SWIPE_MINIMIZE` unless gestures are gameplay
     input (Raiden steering).
   - optional: `on_open(resume, character)`, `on_close`, `on_pause`,
     `status(is_current, paused)` for the card sublabel, and a
     `muse_app_score_t` for best-score persistence.
3. Add one line to `apps/muse_apps_registry.c` (display order;
   add its registry line) and one line to
   `components/muse/CMakeLists.txt`.
4. Sync the new/changed files to both overlay trees, build
   tokenless, and check on hardware: open, Exit button, BOOT exit,
   swipe-away behaviour, card sublabel.

No core file changes. If adding an app seems to need one, the
descriptor API is missing something — extend the API generically,
don't special-case the app in the core.

## Invariants

- I1. The core names no app: `muse_apps.c` includes no app header
  and contains no per-app branch. (Origin: the first prototype
  hardcoded an app enum, both framebuffers, sprite cropping, NVS
  keys, and per-game input/tick branches in the core; the
  2026-12-15 refactor moved all of it behind descriptors.)
- I2. One app open at a time; opening replaces, reopening a paused
  app resumes without reset. Origin: R3/R7; a reset-on-resume would
  silently kill a paused run.
- I3. A paused or closed full-screen app gets no tick and no
  render. Origin: frame budget and the P4 log-backpressure freeze
  lesson — background work must not run behind the user's back.
- I4. Best-score save happens exactly once per run, on the
  running→ended transition, before the settlement render. Origin:
  saving in render or on every tick would rewrite NVS constantly;
  saving after render would miss the NEW RECORD flag.
- I5. Exit is always visible and BOOT always exits, for every app,
  present and future. Origin: Lin, 2026-12-15 — "exit要不也放一个
  按钮吧，避免有人不知道boot按钮在哪里".
- I6. Registry mistakes fail loudly at boot (duplicate id, FULL
  without fb/render, utility without builder), not on tap.

## Tests

- Host simulations compile the game modules directly and exercise
  start → how-to → play → settlement → exit/retry
  (`apps-prototype/sim/`, outside the repo trees): behaviour of the
  apps themselves, unchanged by the framework split.
- Source contract: `grep` shows `muse_apps.c` includes no
  `muse_radio.h` / `muse_game.h` / `muse_shmup.h` (I1).
- ES3C28P tokenless build passes; RAM budget unchanged (framebuffers
  moved to the app files, still PSRAM).
- HARDWARE-GATED: board pass owed — grid, Radio utility + LIVE,
  Mario swipe-pause/resume, Raiden steering, Taiko/Flappy/Clock,
  Exit/BOOT from each app, best score surviving reboot, idle
  autopilot smoothness.
- HARDWARE-GATED (trial R16): 5-dot pager, boot lands on Home,
  swipe right to resident Clock / swipe back, tap-vs-swipe on
  the Clock tile, Apps Clock card opens the same
  Timer/Alarm/Setting menu.
- HARDWARE-GATED / GAP: the grid scrolls vertically beyond 9 cards
  (implemented, no 10th app yet); check tap-vs-scroll when the
  first app beyond one page lands.
