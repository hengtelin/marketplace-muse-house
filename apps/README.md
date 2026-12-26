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
| **CJK text needs a per-app glyph subset.** | `host.text` is ASCII-only. `host.text2` (host_api 2, `"text2"` feature) draws UTF-8/CJK from glyphs generated from your app's own strings into `assets/glyphs.mgly` (≤64 KiB, ~1800 glyphs) — text composed at runtime must be declared in manifest `strings` or it draws `?`. |
| **Sprites are palette art with hard caps; no PNG/JPEG on device.** | `host.sprite` (host_api 2, `"sprites"` feature) draws your own `assets/<name>.mspr` files: ≤64 RGB565 colors, 1-bit alpha (opaque or invisible, no blending), frame ≤128×128, ≤16 frames, ≤24 declared sprites, total assets (glyphs + sprites) ≤512 KiB on SD, decoded resident ≤256 KiB (lazy-loaded, no eviction — a load past the cap is a plain app error). Convert author PNGs with `apps/tools/make_sprite.py`; the firmware has no PNG decoder. |
| **Characters are core-drawn, with a fixed action set.** | `host.avatar` (host_api 2, `"avatar"` feature) draws the selected character (`"player"`), built-ins, or SD characters with 22 whitelisted actions (beta.27: idle/tiptoe/walk/wave/cheer/paw/point/sidehop/dance/sleep; beta.28 adds water/pick/plant/shake/bonk/throw/stir/cast/fish/sit/carry/talk), height 32..200 px, at most 4 draws/frame, with an optional held prop (core catalog or your own sprite). **No lie-down and no leg articulation**: `sleep` is a droop with closed eyes (draw your own "Zzz"), `sit`/`fish` are faked (sink/squash/dangle over a chair/dock you draw). `host.avatar_list` exposes character id/name/kind only (cap 16); the app cannot change the selection or settings. The Store row says "uses your characters". Beta.28 actions need a `host.avatar_actions()` guard to fall back on ≤beta.27 firmware (see Characters). |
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

An app is exactly these files — nothing else, no nested
folders, no PNGs in the app folder:

```
apps/<id>/
  manifest.json
  main.lua
  assets/glyphs.mgly   (only for host.text2 CJK; generated, see below)
  assets/<name>.mspr   (sprites; converted from PNG, see below)
```

`<id>` is lowercase letters, digits and `-`, at most 32 chars
(e.g. `pomodoro`). Copy `pomodoro/` or `snake/` as a starting
point — both are complete, working examples. For Chinese
dialogue, copy `nihao/` (tap-through chat with a choice); for
sprites, copy `farm/` (Tiny Farm: house/tree/crop/icon art,
tap-to-grow crops; author PNGs in `tools/farm-src/`). For
native characters + dialogue, copy `village/` (Tiny Village:
your selected character visits a built-in villager).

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
  (`host.touch`, `host.tap`, `host.clock`, `host.text2`,
  `host.text_width`, `host.sprite`, `host.sprite_size`,
  `host.avatar`, `host.avatar_list`, `host.avatar_actions`);
  v1 apps run
  unchanged on newer firmware, and old firmware refuses a v2
  app plainly instead of half-running it. Do **not** hide v2
  calls behind `if host.touch then … end` guards in a v1
  manifest — the validator rejects that. (The one frozen
  exception is `host.swipe`, which shipped inside v1; guarding
  it for older firmware is still fine.)
- `features` (host_api 2 only): declare every feature your
  code uses, e.g. `"features": ["touch", "clock"]`.
  `host.touch`/`host.tap` need `"touch"`; `host.clock` needs
  `"clock"`; `host.text2`/`host.text_width` need `"text2"`;
  `host.sprite`/`host.sprite_size` need `"sprites"`;
  `host.avatar`/`host.avatar_list`/`host.avatar_actions`
  need `"avatar"`.
  The validator fails if a used feature is not declared, and
  warns if a declared feature is never used.
- `assets` (`"sprites"` apps, required with that feature):
  the sprite ids your app draws, e.g.
  `"assets": ["house", "crop"]`. Ids are `[a-z0-9_-]{1,24}`,
  at most 24, no duplicates — ids, never paths. The list must
  match your `assets/<id>.mspr` files exactly (declared but
  missing, or present but undeclared, fails validation), and
  `host.sprite("name", ...)` literal names must be declared.
- `avatar_cast` (optional, `"avatar"` apps): who may appear,
  e.g. `"avatar_cast": ["player", "ana"]` — at most 4 ids
  (player + up to 3 villagers; built-in ids are `mapupu`,
  `girl`, `ana`, `sketchy`, or an SD character id). The cast
  is validated when the app opens and a missing cast character
  refuses the open plainly, so a Store app must cast player +
  built-ins only — never assume a user's SD characters.
  Without a cast, `who` resolves per call (villagers picked
  from `host.avatar_list`); the validator warns, because
  review cannot see who appears. Literal
  `host.avatar("who", ..., "action")` calls are checked
  against the cast, the action whitelist, and the literal
  prop argument (below); a literal beta.28 action with no
  `host.avatar_actions` reference warns (old-firmware
  guard, below).
- `instructions` (optional, ≤240 chars, ≤5 lines): controls text
  shown on a full-screen How-to-play page every time the app is
  opened fresh (tap to start; the game does not tick behind it).
  Write it for a first-time player: how to move, how to restart.
  Apps without it get a generic touch-zone page.
- `strings` (optional, `"text2"` apps): extra literal text
  your app composes at runtime (fragments joined with `..`,
  a name from `kv`, …), so the glyph-subset tool includes
  those glyphs. ≤64 strings, each ≤512 UTF-8 bytes, and the
  whole manifest stays ≤4 KiB. Digits/ASCII never need it.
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
| `host.text2(x, y, str, color, scale)` | **host_api 2** (`"text2"` feature). UTF-8 text on a 16·scale px em — see below. |
| `host.text_width(str, scale)` | **host_api 2** (`"text2"` feature). Px width `host.text2` would advance, for centering/wrapping. |
| `host.sprite(name, x, y, frame, flip_x, scale)` | **host_api 2** (`"sprites"` feature). Draw declared sprite `name` at top-left `(x, y)` — see below. |
| `host.sprite_size(name)` | **host_api 2** (`"sprites"` feature). `w, h, frames`, or `nil` for an undeclared name. |
| `host.avatar(who, x, feet_y, height_px, action, t[, flip_x[, mood[, prop]]])` | **host_api 2** (`"avatar"` feature). Draw a native character — see below. Returns bbox `w, h, anchor_x, anchor_y, anchor_angle` or `nil, err`. |
| `host.avatar_list()` | **host_api 2** (`"avatar"` feature). Array of `{id=, name=, kind=}` (player, built-ins, SD), capped at 16. |
| `host.avatar_actions()` | **host_api 2** (`"avatar"` feature, beta.28+). Array of supported action strings, or `nil, err` without the feature. `nil` itself on ≤beta.27 — guard with `if host.avatar_actions` (see below). |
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

### CJK text (host_api 2, `text2` feature)

`host.text2(x, y, str, color[, scale])` draws UTF-8 text.
`scale` is an integer multiplier of a 16 px em, clamped
1..4 (default 1): line height is `16*scale`. ASCII is
halfwidth (advance `8*scale`, from the built-in font,
stretched to the em so mixed text shares a baseline);
non-ASCII glyphs are fullwidth (advance `16*scale`).
`host.text_width(str[, scale])` returns the exact advance in
px — use it to center and to wrap; wrapping and dialogue
paging are app logic, `text2` never wraps. At most 512 bytes
are decoded per call, and the call charges its clipped
bounding box to the draw budget. An unknown codepoint, and
each invalid UTF-8 byte, draws `?`.

There is no CJK font in the firmware. Instead, your app
carries a **glyph subset**: exactly the glyphs its strings
use, rasterized at authoring time into
`assets/glyphs.mgly` (16×16 1bpp, 36 B/glyph, ≤64 KiB
resident — a dialogue set of ~400 glyphs is ~14 KiB).
Generate or refresh it whenever your strings change:

```
python3 apps/tools/make_glyphs.py apps/<id>
```

The tool scans `main.lua` string literals plus the manifest
`strings` list and rasterizes from an OFL CJK font (system
Noto Sans CJK by default; `--font PATH` to pin another).
Commit the generated atlas with your app. The validator
fails if any needed glyph is missing from the atlas, so a
missing glyph is a PR error, not a `?` on device. The one
way to still get `?` is composing text at runtime that was
never declared — put those fragments in manifest `strings`.
An ASCII-only `text2` app needs no atlas at all.

Old firmware note: a `text2` app declares `host_api: 2` with
the `"text2"` feature, so firmware without phase 2 hides it
in the Store instead of half-installing it.

### Sprites (host_api 2, `sprites` feature)

```lua
host.sprite("house", 16, 80)                  -- frame 1, scale 1
host.sprite("crop", x, y, stage)              -- frame = stage
host.sprite("tree", 258, 84, 1, true)         -- flip_x mirrors
host.sprite("icon", 8, 6, 1, false, 2)        -- integer scale
local w, h, frames = host.sprite_size("house")  -- or nil
```

`frame` is **1..frames** (default 1, clamped), `scale` is
integer **1/2/3** nearest-neighbour (clamped). Drawing is
alpha-masked (transparent pixels leave the screen alone) and
clipped; each call charges its clipped bounding box to the
draw budget, and an over-budget call is dropped whole.
Painter's order is call order — draw background sprites
first. `host.sprite_size` returns `nil` only for an
undeclared name; drawing an undeclared name, or a declared
sprite whose file is missing/corrupt, is a plain app error
(the app closes with that message, nothing partial drawn).

Art workflow: draw PNGs (hard edges — alpha below 128 is
transparent, above is opaque, no blending; ≤64 colors after
RGB565 quantization, the tool errors instead of dithering),
keep the PNG sources **outside** the app folder, convert:

```
python3 apps/tools/make_sprite.py house.png apps/<id>/assets/house.mspr
python3 apps/tools/make_sprite.py crop.png apps/<id>/assets/crop.mspr --frames 4
python3 apps/tools/make_sprite.py --info apps/<id>/assets/crop.mspr
```

Multi-frame sheets stack frames **vertically** in the PNG
(height = frame height × frames; `--frame-height H` also
works). Conversion is deterministic (same PNG → same bytes,
palette in first-appearance order). Declare every sprite in
manifest `assets` (above); the validator checks the declared
set matches the files, every `.mspr` parses, literal draw
names are declared, and total assets (glyphs + sprites) fit
512 KiB. On device, sprites load lazily on first use into a
256 KiB decoded resident cap (separate from the Lua heap, no
eviction) and are freed when the app closes or is unloaded
for speech/OTA/install — size your working set to fit, or
split art across frames/sheets. The `farm/` sample is the
worked example (PNGs in `tools/farm-src/`).

Old firmware note: a `sprites` app declares `host_api: 2`
with the `"sprites"` feature and catalog `files[]` sprite
paths, so firmware without phase 3 (beta.25 and older) hides
it in the Store instead of half-installing it. Pushing a
sprites app to such firmware is refused at the manifest gate
the same way.

### Characters (host_api 2, `avatar` feature)

```lua
local w, h = host.avatar("player", 105, 158, 104, "tiptoe", t)
host.avatar("ana", 218, 158, 104, "wave", act_t, true, 1)
local list = host.avatar_list()  -- {id=, name=, kind=} x <=16
local _, _, ax, ay = host.avatar("player", 105, 158, 104,
                                 "water", t)  -- can spout
```

`who` is `"player"` (the character selected on Home), a
built-in id (`mapupu` / `girl` / `ana` / `sketchy`), or an SD
character id. `x` is **centre-x** and `feet_y` is the floor
line; `height_px` is clamped to **32..200**. The character is
alpha-composited over whatever you already drew, in call
order (painter's algorithm — draw the scene, then the
characters, then dialogue). `flip_x` mirrors the figure (walk
left; a `point` points the facing way). `mood` is 0 idle /
1 happy / 2 sad (clamped); the character's own expression
rules are core-enforced — a no-mouth character never gains a
mouth from mood or action.

Actions (22): `idle`, `tiptoe`, `walk`, `wave`, `cheer`,
`paw`, `point`, `sidehop`, `dance`, `sleep` (beta.27), plus
`water`, `pick`, `plant`, `shake`, `bonk`, `throw`, `stir`,
`cast`, `fish`, `sit`, `carry`, `talk` (beta.28 — additive
under host_api 2, same `"avatar"` feature; there is no
host_api 3 and no manifest change). One-shots run once and
then hold neutral — `t` past the duration never wraps:
`wave`/`paw`/`point` 1.5 s, `pick` 1.4 s, `plant` 1.2 s,
`bonk` 0.7 s, `throw` 0.8 s, `cast` 0.9 s. The rest loop or
hold. `sidehop` hops in place — your app moves `x`. `t` is
seconds into the action and **app-driven** (accumulate
`dt_ms` yourself), so freezing a character during dialogue
is just not advancing its `t`.

Pose limits, stated plainly: there is **no lie-down and no
leg articulation**. `sleep` is a droop with closed eyes —
draw your own "Zzz". `sit`/`fish` are faked (sink, squash,
dangling feet): for those two, `feet_y` is the **seat
contact line**, and your app draws the chair/dock *before*
the avatar call so the character sits on it. `talk` owns
`mouth_open` (mood still bends the pose; a no-mouth
character never gains a mouth). `pick`'s crop appears at
the lift phase, `plant`'s seed disappears once planted,
and `throw`'s item vanishes at release — spawn your
projectile from the returned anchor (below).

Props: the optional 9th argument `prop` is what the paws
hold. Absent/`nil` = the action default (`water`→`"can"`,
`pick`→`"crop"`, `plant`→`"seed"`, `bonk`→`"hammer"`,
`throw`→`"item"`, `stir`→`"spoon"`, `cast`/`fish`→`"rod"`,
`carry`→`"bucket"`, everything else empty paws). `""` forces
empty paws. The core catalog — `"can"`, `"hammer"`, `"rod"`,
`"bucket"`, `"spoon"`, `"seed"`, `"crop"`, `"item"` — is
drawn in fixed colours for every character. `"sprite:<name>"`
holds your own declared sprite instead (needs the
`"sprites"` feature and `<name>` in manifest `assets`;
grip = sprite centre-bottom, scaled to fit 0.55×height,
rotated by the anchor angle, frame 1) — that is how crop
variants avoid bloating the core catalog. An unknown prop
returns `nil, "bad prop"` and draws nothing. Prop extent is
capped at 1.2×height; the bbox is action/prop-aware and the
pixel charge is the clipped expanded bbox (the beta.27
actions with no prop keep their exact old bbox). Still at
most 4 avatar draws/frame.

Anchors: a successful draw returns
`w, h, anchor_x, anchor_y, anchor_angle`. The anchor is the
prop tip / spout / rod tip in screen (framebuffer)
coordinates — the paw itself when there is no prop or it is
hidden — with `flip_x` already applied. `anchor_angle` is
radians in screen coordinates (0 = right, positive
clockwise, y down). Use it for water droplets, a fishing
line, a thrown projectile's start point, sparkles at a
picked crop.

Returns the drawn bounding box `w, h` (for tap hit-testing)
plus the anchor above, or `nil, err` and draws nothing:
`"bad action"`, `"bad prop"`,
`"no character"` (who does not resolve — fall back to another
villager), `"not in cast"`, `"avatar draw cap"` (more than 4
avatar draws in one frame; excess dropped), `"draw budget"`,
`"avatar feature not declared"` (all three avatar calls
refuse unless the manifest declares the `"avatar"` feature
— the declaration is what puts the disclosure chip on the
Store row).
The clipped bbox is charged to the draw pixel budget like
every draw call. Declare `avatar_cast` (above) so review sees
who appears; the Store row carries a "uses your characters"
chip, because `avatar_list` exposes SD character names.
Your app cannot change the selected character or any setting;
the Home selection is restored when the app closes. The
`village/` sample is the worked example.

Old firmware note: an `avatar` app declares `host_api: 2`
with the `"avatar"` feature, so firmware without phase 4
(beta.26 and older) hides it in the Store instead of
half-installing it. Pushing one to such firmware is refused
at the manifest gate the same way. The beta.28 action pack
is different: it is additive, so a beta.27 gadget *does*
run your app — but `host.avatar_actions` is `nil` there and
a beta.28 action returns `nil, "bad action"` drawing
nothing, so an unguarded app shows an invisible player.
Query once at open and fall back:

```lua
local acts = {}
if host.avatar_actions then
  for _, a in ipairs(host.avatar_actions()) do acts[a] = true end
end
local water = acts.water and "water" or "paw"  -- beta.27-safe
```

The validator warns when a literal beta.28 action is used
with no `host.avatar_actions` reference in the source.

## Submitting (pull request flow)

1. Fork, add `apps/<id>/manifest.json` + `apps/<id>/main.lua`
   (+ `assets/glyphs.mgly` from `make_glyphs.py` for CJK,
   + `assets/<name>.mspr` from `make_sprite.py` for sprites,
   declared in manifest `assets`).
2. Run the validator locally and commit the regenerated
   catalog with your app:

   ```
   python3 apps/tools/validate_apps.py
   ```

   It checks the manifest (including `host_api` 1-or-2 and
   `features` covering the calls you actually make — a v2 call
   in a v1 manifest fails), the size cap, forbidden globals
   (`io`, `os`, `load`, `require`, …) and that every `host.*`
   call is on the whitelist for your declared `host_api`,
   glyph coverage for `text2` apps (every non-ASCII codepoint
   in literals + manifest `strings` present in the atlas),
   sprite declaration/file match + `.mspr` format + caps for
   `sprites` apps, avatar cast/action/prop literal checks
   and the beta.28-action guard warning for `avatar` apps,
   then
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
