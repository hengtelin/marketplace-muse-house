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

## The two ways an app reaches a gadget

1. **Store (this folder).** You open a PR adding `apps/<id>/`.
   A reviewer reads the Lua source (that readability is the
   point of Lua here), CI runs the validator, and on merge the
   app appears in `catalog.json`. On the gadget, Apps → **Store**
   lists the catalog; tapping Install downloads the app to SD
   `/apps/<id>/`, verifies its SHA-256 against the catalog, and
   it joins the Apps grid.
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
- `host_api` is `1`. If a future firmware adds host functions,
  it will accept a higher number; old apps keep working.
- `instructions` (optional, ≤240 chars, ≤5 lines): controls text
  shown on a full-screen How-to-play page every time the app is
  opened fresh (tap to start; the game does not tick behind it).
  Write it for a first-time player: how to move, how to restart.
  Apps without it get a generic touch-zone page.
- `permissions` must be `[]`. Version 1 of the host API has no
  network, no file access, no settings access and no way to
  message Muse — there is nothing to grant, by design (see
  "What apps cannot do").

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
| `host.tone(freq_hz, dur_ms)` | Short beep. |
| `host.kv_get(key)` | Your app's saved string for `key`, or `nil`. |
| `host.kv_set(key, value)` | Save a string under `key`. Namespaced per app; other apps cannot read it. Keep values small (scores, settings). |
| `host.rand(n)` | Random integer in `1..n`. |
| `host.now_ms()` | Monotonic milliseconds since boot. |

Exiting is not the app's job: the core always shows its Exit
button (BOOT also exits) and an app cannot block or hide it.

### Limits

- One app runs at a time; opening another (or speaking, an OTA
  update, or an add-on install) unloads it first.
- Heap cap 256 KiB per app. Allocate freely for a game board,
  not for a photo album.
- Instruction budget per frame: a runaway `while true` is
  stopped and the gadget returns to the Apps grid instead of
  hanging. Do bounded work per frame; spread long jobs across
  frames.
- `main.lua` ≤ 256 KiB, source only.

## What apps cannot do

This is deliberate, and it is why a stranger's app is safe to
install from the Store:

- **No network.** There is no host function that can open a
  connection, so an app cannot leak your pairing token or
  anything else off the device.
- **No files, settings or token access.** An app cannot read
  the SD card, NVS or settings. Its only storage is its own
  `kv_get`/`kv_set` strings.
- **No messaging Muse.** There is no send function in the
  whitelist; an app cannot secretly talk to your Muse. It can
  only draw, read buttons, beep, and save its own small
  key-values.

## Submitting (pull request flow)

1. Fork, add `apps/<id>/manifest.json` + `apps/<id>/main.lua`.
2. Run the validator locally and commit the regenerated
   catalog with your app:

   ```
   python3 apps/tools/validate_apps.py
   ```

   It checks the manifest, the size cap, forbidden globals
   (`io`, `os`, `load`, `require`, …) and that every `host.*`
   call is on the whitelist, then rewrites `apps/catalog.json`
   with each app's size and SHA-256. CI runs the same script
   with `--check`, so a stale catalog fails the PR.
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
