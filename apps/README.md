# Apps for the Muse gadget (Lua)

This folder holds small apps for the Muse gadget, written in
plain Lua source. Anyone can propose one with a pull request —
including by asking their own Muse to write it. Apps here are
**not compiled into the firmware**. The gadget downloads them
from this folder's catalog (see below), installs them on its
microSD card, and shows them in the Apps menu next to the
built-in apps. No firmware update, no restart.

Design and security model: [../docs/design/lua-apps.md](../docs/design/lua-apps.md).
This README is the author guide: everything you (or your Muse)
need to write an app that passes review.

## What apps cannot do (read this first)

These limits are deliberate and stated up front, so you can
decide whether your app idea fits before writing it. Some are
permanent (they are why a stranger's app is safe to install
from the Store); the rest are current caps.

| Limit | What it means for your app |
|---|---|
| **No network, files, settings, token, or messaging Muse — permanent.** | No host function reaches them, so an app cannot leak the pairing token or secretly talk to Muse. It can only draw, read input, beep, and save its own key-values. |
| **Single touch only.** | One finger point at a time; no pinch or multitouch. `host.touch`/`host.tap` (host_api 2) report that one point. |
| **One app at a time, no background run, no auto-resume.** | Speaking, an OTA update, or an install unloads the app. Use `kv` (+ `host.clock` on host_api 2) to recompute state on the next open. |
| **Full-screen only; the app cannot exit itself or return values.** | The core Exit button and BOOT always exit; an app cannot block or hide them. |
| **Heap 256 KiB, 50k instructions/frame, draw budget 4 screens/frame.** | Allocate for a game board, not a photo album. A runaway loop is stopped and the gadget returns to the Apps grid. Draw calls past the budget are dropped. |
| **`kv` strings only, capped.** | host_api 1: 64 keys, 128 B per value, ~8 KB total. host_api 2: 128 keys, 512 B per value, 32 KB total. Scores/settings/saves, not documents. |
| **Audio is beep only.** | `host.tone(freq, dur)` (queue of 4). No music, PCM, or microphone. |
| **BOOT exits; it is not app input.** | Design controls around touch zones / swipe / touch coordinates. |
| **Lua subset.** | No `io`/`os`/`package`/`debug`/`coroutine`/`require`; numbers are int32/float32; source ≤ 256 KiB, never bytecode. |
| **Text is ASCII; no sprite/asset files yet.** | `host.text` is a small ASCII font (non-ASCII draws `?`). An app is exactly `manifest.json` + `main.lua`; draw with shapes and text. (CJK text and sprites are later host_api phases.) |
| **Apps grid scan cap.** | Up to 16 installed Lua apps are shown (host_api 2 firmware; older firmware shows 8). |

## The two ways an app reaches a gadget

1. **Store (this folder).** You open a PR adding `apps/<id>/`.
   A reviewer reads the Lua source (that readability is the
   point of Lua here), CI runs the validator, and on merge the
   app appears in `catalog.json`. On the gadget, Apps → **Store**
   lists the catalog; tapping Install downloads the app to SD
   `/apps/<id>/`, verifies its SHA-256 against the catalog, and
   it joins the Apps grid. An app that needs a newer `host_api`
   than the firmware supports shows a "Needs firmware update"
   badge with Install disabled — it is never half-installed or
   half-run.
2. **Your own Muse pushes it.** Your Muse can write an app just
   for you and push it straight to your gadget's SD card
   (`file.put_url`, kind `app`) — same route as character push.
   Seconds, no PR, no OTA. It runs under exactly the same
   sandbox as a Store app.

OTA stays firmware-only either way.

## Writing an app

An app is exactly two files:

```
apps/<id>/
  manifest.json
  main.lua
```

`<id>` is lowercase letters, digits and `-`, at most 32 chars
(e.g. `pomodoro`). Copy `pomodoro/` or `snake/` as a starting
point — both are complete, working examples.

### manifest.json

```json
{
  "id": "pomodoro",
  "name": "Pomodoro",
  "version": "0.1.0",
  "author": "marketplace-house",
  "description": "Focus timer with work/break cycles.",
  "entry": "main.lua",
  "host_api": 1,
  "permissions": []
}
```

- `id` must equal the folder name; `name` ≤ 32 chars (it is
  shown on the Apps card); `description` ≤ 140 chars (shown in
  the Store); `version` is `X.Y.Z` — bump it when you change
  the app, the Store offers the update by version.
- `host_api` is `1` or `2`: the **minimum** host API your app
  needs. Declare `1` unless you call a host_api 2 function
  (`host.touch`, `host.tap`, `host.clock`); v1 apps run
  unchanged on newer firmware, and old firmware refuses a v2
  app plainly instead of half-running it. Do **not** hide v2
  calls behind `if host.touch then … end` guards in a v1
  manifest — the validator rejects that. (The one frozen
  exception is `host.swipe`, which shipped inside v1; guarding
  it for older firmware is still fine.)
- `features` (host_api 2 only): declare every feature your
  code uses, e.g. `"features": ["touch", "clock"]`.
  `host.touch`/`host.tap` need `"touch"`; `host.clock` needs
  `"clock"`. The validator fails if a used feature is not
  declared, and warns if a declared feature is never used.
  `"sprites"`, `"text2"` and `"avatar"` are recognized names
  for later phases — they have no host calls yet, so declaring
  one today only earns that warning.
- `instructions` (optional, ≤240 chars, ≤5 lines): controls text
  shown on a full-screen How-to-play page every time the app is
  opened fresh (tap to start; the game does not tick behind it).
  Write it for a first-time player: how to move, how to restart.
  Apps without it get a generic touch-zone page.
- `permissions` must be `[]`. Neither host_api 1 nor 2 has
  network, file access, settings access or a way to message
  Muse — there is nothing to grant, by design (see "What apps
  cannot do").

### main.lua

Plain Lua source (never bytecode), at most 256 KiB. The screen
is 320×240. Define two global functions:

- `init()` — called once when the app opens.
- `frame(dt_ms)` — called every frame (~30 fps); `dt_ms` is
  milliseconds since the last frame. Draw the whole screen
  here; there is no retained scene.

The standard `math`, `string` and `table` libraries are
available. `io`, `os`, `package` and `debug` are not loaded at
all, and `load` / `require` / `dofile` do not exist.

### Host API (the complete whitelist)

Everything an app can do goes through the `host` table. This
list is complete — if a function is not here, it does not exist:

| Call | Meaning |
|---|---|
| `host.clear(color)` | Fill the screen. `color` is `0xRRGGBB`. |
| `host.rect(x, y, w, h, color)` | Filled rectangle. |
| `host.circle(x, y, r, color)` / `host.line(x1, y1, x2, y2, color)` | Filled circle / 1px line. |
| `host.width` / `host.height` | 320 / 240. |
| `host.text(x, y, str, color, scale)` | Text at top-left `(x, y)`; `scale` 1 is small, 2 medium, 4 large. |
| `host.buttons()` | Button bitmask: UP=1, DOWN=2, LEFT=4, RIGHT=8, A=16, B=32. Touch zones set these (top=UP, bottom=DOWN, sides=LEFT/RIGHT, centre+corners=A/B). Compare with the previous frame for press edges (see the samples). |
| `host.swipe()` | Queued finger-slide direction bit (UP/DOWN/LEFT/RIGHT) or 0, consumed on read (beta.23+). Sliding ~28 px queues one and re-anchors, so steering games (Snake) turn without lifting or covering the screen. Guard with `host.swipe and host.swipe()` for older firmware. |
| `host.touch()` | **host_api 2** (`"touch"` feature). Returns `x, y, down` for the single touch point — see below. |
| `host.tap()` | **host_api 2** (`"touch"` feature). Returns `x, y` of a queued tap, or `nil` — see below. |
| `host.clock()` | **host_api 2** (`"clock"` feature). Wall-clock local time, or `nil` if never set — see below. |
| `host.tone(freq_hz, dur_ms)` | Short beep (queue of 4). |
| `host.kv_get(key)` | Your app's saved string for `key`, or `nil`. |
| `host.kv_set(key, value)` | Save a string under `key`. Namespaced per app; other apps cannot read it. Caps: host_api 1 — 64 keys, 128 B/value, ~8 KB total; host_api 2 — 128 keys, 512 B/value, 32 KB total. |
| `host.rand(n)` | Random integer in `1..n`. |
| `host.now_ms()` | Monotonic milliseconds **since the app opened** (not since boot). For wall-clock time use `host.clock()` (host_api 2). |

Exiting is not the app's job: the core always shows its Exit
button (BOOT also exits) and an app cannot block or hide it.

### Touch coordinates (host_api 2)

Single touch only — no pinch or multitouch.

- `host.touch()` → `x, y, down`. While the finger is down this
  is its current position. **When `down` is false, `x, y` are
  the last (stale) position — do not act on them** except as a
  drag-release point.
- `host.tap()` → `x, y`, or `nil` if no tap is queued. A tap
  is press+release within 350 ms with under 16 px of travel.
  Taps queue (4 deep) and are consumed on read, so poll it
  every frame.
- Tapping the core Exit button produces no app tap and no
  touch-down. Queued taps and touch state are cleared when
  the How-to-play page is dismissed and when the app
  opens/closes.
- Dragging queues both swipe directions and touch movement.
  Pick one input model per screen (zones, swipe, or
  coordinates) instead of mixing them.

### Wall clock (host_api 2)

`host.clock()` returns, in local time (the timezone picked on
the gadget):

```lua
local days, sec, year, mon, day, hh, mm, ss, wday (1=Sunday..7), synced =
  host.clock()
```

or `nil` when the clock has never been set. `days` + `sec`
(seconds of day) are exact integers — use them for elapsed
time instead of a raw epoch:

```lua
elapsed_s = (days2 - days1) * 86400 + (sec2 - sec1)
```

`synced` is false when the time is restored/manual rather
than NTP-verified this boot: roughly right, not exact. Apps
doing offline growth (save a timestamp in `kv`, compare on
the next open) must tolerate the clock jumping in either
direction. The clock is read-only: no setting it, no alarm
access, no timezone name.

## Submitting (pull request flow)

1. Fork, add `apps/<id>/manifest.json` + `apps/<id>/main.lua`.
2. Run the validator locally and commit the regenerated
   catalog with your app:

   ```
   python3 apps/tools/validate_apps.py
   ```

   It checks the manifest (including `host_api` 1-or-2 and
   `features` covering the calls you actually make — a v2 call
   in a v1 manifest fails), the size cap, forbidden globals
   (`io`, `os`, `load`, `require`, …) and that every `host.*`
   call is on the whitelist for your declared `host_api`, then
   rewrites `apps/catalog.json` (`catalog_version: 2`: each
   app's `host_api`, `features`, and `files` with size +
   SHA-256 per file, plus the v1 `size`/`sha256` of
   `main.lua` for older Stores). CI runs the same script with
   `--check`, so a stale catalog fails the PR.
3. Open the PR. Review is a human (or the maintainer's Muse)
   reading your `main.lua` — keep it readable, comment the
   non-obvious parts, and say in the PR what the app does and
   how the buttons work. The validator is a lint, not a proof;
   review of the source is the real gate, so obfuscated code
   will not merge.
4. On merge, the app is in the catalog and every gadget's
   Store can install it. Updates are the same flow with a
   bumped `version`.

`catalog.json` is generated — never edit it by hand.
