# Lua apps (repo `apps/` folder + on-gadget Store)

Status: designed for v1.6.2-beta.16, remote open beta.17,
hardening fixes beta.18 (beta prereleases; stable Latest
stays v1.6.1), board checks owed (below). `host_api` v2
phase 1 (touch coordinates + wall clock, kv/scan cap raises,
catalog v2, beta.24), phase 2 (CJK `host.text2` + per-app
glyph subset, beta.25), phase 3 (sprites/assets, beta.26),
phase 4 (native characters `host.avatar`, beta.27) and the
beta.28 avatar action pack (12 additive actions + props +
anchors + `host.avatar_actions`, same host_api 2 / `"avatar"`
feature, no host_api 3)
are specified below; each phase is its
own beta with publish gate, Lin's go, and board checks —
nothing here claims a phase is board-verified until Lin
reports it.
Runtime choice made by Lin, 2026-12-24, after a Lua-vs-WASM
bakeoff: **Lua**, because "user asks their own Muse to write
an app and push it" is the strong scenario — Lua source is
readable, needs no compiler, and a reviewer (human or the
maintainer's Muse) can read exactly what an app does before
it merges. Related: [apps.md](apps.md),
[addons.md](addons.md),
[unit-control-push.md](unit-control-push.md),
[ota-update.md](ota-update.md),
[versioning.md](versioning.md).
Author guide: [`apps/README.md`](../../apps/README.md) —
wording there and here is kept in sync; the README is what
app authors follow, this doc is why it is shaped that way.

Goal: new gadget apps without a firmware release. Apps live
in the repo's top-level `apps/` folder, anyone can propose
one by pull request, and the folder is **not compiled into
firmware**. The gadget downloads apps from the folder's
catalog into its microSD card. A user's own Muse can also
push an app straight to their gadget. OTA stays
firmware-only.

## Limitations, decision-first

Stated before the API, because v1's capability limits were
not stated at decision time (Lin, 2026-12-25: touch
coordinates, sprites, clock and CJK were buried in
docs/headers; only the security limits were explicit).
`apps/README.md` carries this table at the top for authors;
it is the same list, kept in sync. V2 keeps these limits
**by design**:

| Limit | Stance |
|---|---|
| No network / file / settings / token / send-to-Muse | **Unchanged, permanent.** No host function reaches them (the token-leak / secret-message block). |
| Single touch, no pinch/multitouch | Hardware/LVGL point is single. Stated in the author README. |
| One app at a time; unload before speak/OTA/install; no background run, no auto-resume | Unchanged (memory). `kv` + wall clock make resume-by-recompute possible. |
| Full-screen only; app cannot self-exit or return values to Muse | Unchanged. Exit/BOOT core-owned. |
| Heap 256 KiB, 50k instr/frame, draw budget 4 screens/frame | Unchanged caps; later v2 draw calls charge the same pixel budget. |
| `kv` strings only | v1: 64 keys / 128 B value / ~8 KB. v2 raises to 128 keys / 512 B / 32 KB (farm save); coalesced writes. |
| Audio: beep only (`tone`, queue 4) | Unchanged in v2. PCM/music/mic would be a separate design. |
| BOOT exits, not app input | Unchanged. |
| Lua subset (no coroutine/utf8/require, int32/float32, source ≤256 KiB) | Unchanged. |
| CJK needs a per-app glyph subset | `host.text` ASCII-only; `host.text2` (phase 2) draws UTF-8 from `assets/glyphs.mgly` generated from the app's strings (≤64 KiB resident); composed text must be declared in manifest `strings`. |
| Sprites are palette art with hard caps; no PNG on device | `host.sprite` (phase 3) draws `assets/<name>.mspr`: ≤64 RGB565 colors, 1-bit alpha, frame ≤128×128, ≤16 frames, ≤24 declared, total assets ≤512 KiB, decoded resident ≤256 KiB lazy/no-eviction. Author PNGs convert via `apps/tools/make_sprite.py`. |
| Characters are core-drawn, fixed actions, no lie-down / no leg articulation | `host.avatar` (phase 4 + beta.28 pack) draws player/built-ins/SD characters with 22 whitelisted actions, ≤4 draws/frame, optional held prop (core catalog or app sprite). Rig feet only lift, so `sleep` is a droop + closed eyes (app draws "Zzz") and `sit`/`fish` are faked over an app-drawn chair/dock. Beta.28 actions on ≤beta.27 firmware draw nothing unless the app guards with `host.avatar_actions()` and falls back. |
| Scan shows ≤8 installed Lua apps | Raised to 16 in v2 phase 1 (grid paging already exists). |

What v2 phase 1 fixes: touch coordinates and wall clock.
Phase 2 fixes CJK text. Phase 3 fixes sprites/assets.
Phase 4 fixes native character drawing (`host.avatar`):
core-drawn characters with a fixed action set, at most 4
draws/frame, and `host.avatar_list` exposing character
id/name/kind only (cap 16) — the app cannot change the
selection or settings, and the Store row says "uses your
characters". The beta.28 action pack widens that action
set for farm/minigame scenes (water/pick/bonk/sit-fish
first) without a new host_api or feature: additive action
strings, a held-prop argument, anchor returns, and a
capability query so apps degrade on ≤beta.27 firmware
instead of showing an invisible player.

## User steps

1. Apps menu gains a **Store** card (always present; it is a
   core card, not an installed app). Opening it fetches the
   catalog and lists each app: name, description, version,
   and state (not installed / installed / update available).
2. Tap **Install**: the gadget downloads the app over Wi-Fi
   (progress + **Cancel**), verifies it, installs it to SD
   `/apps/<id>/`, and it appears as a card in the Apps grid.
   No firmware update, no restart. **Update** and **Remove**
   (with a confirm step) work the same way from the Store
   list. A catalog entry whose `host_api` is newer than the
   firmware supports shows a "Needs firmware update" badge,
   Install disabled, no download attempted; an installed v2
   app on downgraded firmware is skipped by the grid scan
   (manifest gate), `kv` and files untouched, and reappears
   after re-upgrade.
3. Tap the app's card to run it, full screen, like a built-in
   game. The core Exit button and BOOT always exit; an app
   cannot block or hide them.
4. Or skip the Store: ask your Muse for an app ("make me a
   breathing timer") and it pushes one to your gadget's SD
   card directly (`file.put_url`, kind `app`). It appears in
   the Apps grid seconds later, under exactly the same
   sandbox as a Store app.
5. Any failure (no Wi-Fi, catalog unreachable, no SD card,
   verify failed) shows a plain reason and a **Retry**;
   already-installed apps keep running offline.

## Where apps come from

```
repo apps/<id>/manifest.json + main.lua   (PR-reviewed source)
        |  apps/tools/validate_apps.py (CI gate on the PR)
        v
repo apps/catalog.json                    (generated: id, name,
        |                                  version, size, sha256…)
        |  gadget fetches over HTTPS (URL pinned in firmware)
        v
Store card -> download -> verify -> SD /apps/<id>/ -> Apps grid

own Muse --file.put_url kind:"app"--> SD /apps/<id>/ -> Apps grid
```

- The catalog URL and the per-app file URLs are pinned in
  firmware to this repo's `apps/` folder on the default
  branch. HTTPS only, redirects followed, HTTPS→HTTP
  downgrade refused (reused from OTA/add-ons). The catalog
  is not signed in v1; integrity of each app comes from the
  SHA-256 in the catalog, and trust in the catalog comes
  from PR review of the repo — the same trust root as the
  firmware releases themselves.
- Catalog format (`catalog_version: 2`, v2 phase 1): one
  entry per app with `id`, `name`, `version`, `author`,
  `description`, `host_api`, `features`, `permissions`,
  `files: [{path, size, sha256}]` covering `manifest.json`,
  `main.lua`, and every asset (`assets/glyphs.mgly`, phase 2;
  flat `assets/<name>.mspr` sprites, phase 3) — any other
  `files[]` path hides the entry — **plus the v1
  `size`/`sha256` fields** (of
  `main.lua`) so an old Store's list rendering does not
  break on a v2 catalog. Generated by the validator, never
  hand-edited; CI runs the validator with `--check` so a
  stale catalog fails the PR.
- Old firmware safety: a beta.16–23 Store parses the v2
  catalog, downloads manifest + `main.lua` only, and its
  manifest parse already refuses a `host_api` newer than
  supported ("app needs a newer firmware"), so a v2 app
  cannot half-install on old firmware; worst case is a
  plain refusal. A phase-2 `text2` app on beta.24 firmware
  (host_api 2 but no `text2` feature) is hidden in the Store
  for its unknown feature — never downloaded, never
  half-installed; it appears once the firmware updates. A
  phase-3 `sprites` app on beta.25-or-older firmware is
  hidden the same way twice over (unknown `sprites` feature
  and unknown `assets/*.mspr` `files[]` paths), and a push of
  it is refused at the manifest gate (unknown feature) before
  anything installs; the `assets[]` invoke field alone is
  ignored by old firmware, which is why the manifest
  declaration is the gate. Firmware without the Lua runtime ignores
  all of this: the `apps/` folder is inert data until a
  gadget with the runtime fetches it.

## Runtime and sandbox

- One Lua state per running app, created on open, destroyed
  (`lua_close`) on exit. **One app at a time**, same as
  built-in apps (apps.md R3).
- Only base + `math` + `string` + `table` libraries are
  loaded. `io`, `os`, `package` and `debug` are **not loaded
  at all**; `load`, `loadstring`, `loadfile`, `require`,
  `dofile` are removed from globals. Source only: bytecode
  chunks are refused at load.
- The app defines `init()` (once on open) and
  `frame(dt_ms)` (every frame, ~30 fps, 320×240 full
  screen). It draws the whole screen each frame; there is
  no retained scene and no character pane in v1.
- Heap cap **256 KiB per app**, enforced by a counting
  allocator on the Lua state. Exceeding it kills the app
  with a plain error and returns to the Apps grid; it must
  never take the gadget down or starve other subsystems.
- Instruction budget per `init()`/`frame()` call, enforced
  with a count hook. A runaway `while true` is stopped,
  the app is unloaded, and the gadget returns to the Apps
  grid instead of hanging. (Exact budget is a board-tuning
  number; it must leave the 30 fps tick and input routing
  comfortable headroom with XIP-from-PSRAM off, beta.14.)
- **Unload-before rule:** a running Lua app is unloaded
  before speech (`audio.speak` / `audio.play_data`), OTA
  check/install, add-on install, and any `file.put_url`
  install — the same quiesce list as add-ons (addons.md),
  so an app can never fight PicoTTS or an update for
  memory. It does not auto-resume afterwards; its `kv`
  state survives.

### Host API v1 + v2 phases 1–4 + beta.28 (complete whitelist)

Everything an app can do goes through the `host` table.
This list is complete — the v2 whitelist is exactly 25
names; if a function is not here, it does not exist, and
the validator rejects any other `host.*` call before merge.
Rows marked **v2** exist only for apps
declaring `"host_api": 2` (see versioning below):

| Call | Meaning |
|---|---|
| `host.clear(color)` | Fill the screen, `color` = `0xRRGGBB`. |
| `host.rect(x, y, w, h, color)` | Filled rectangle. |
| `host.text(x, y, str, color, scale)` | Text at top-left `(x, y)`; scale 1/2/4. |
| `host.buttons()` | Bitmask UP=1, DOWN=2, LEFT=4, RIGHT=8, A=16, B=32 (touch zones). |
| `host.swipe()` | Queued finger-slide direction bit or 0, consumed on read (beta.23). ~28 px slide queues one and re-anchors; steering without lifting or covering the screen. Also `host.circle/line/width/height`. |
| `host.touch()` | **v2.** `x, y, down` for the single touch point. When up, `x, y` are the last position, **stale — do not act on them** (kept so drag-release handlers keep the release point). |
| `host.tap()` | **v2.** Queued tap `x, y` or `nil`; tap = press+release ≤350 ms, <16 px travel; 4-entry ring, consumed on read. |
| `host.clock()` | **v2.** `days, sec, year, mon, day, hh, mm, ss, wday (1=Sunday..7), synced` local time, or `nil` when the clock was never set. |
| `host.text2(x, y, str, color, scale)` | **v2 phase 2.** UTF-8 on a 16·scale em (scale clamped 1..4): ASCII halfwidth advance 8·scale, non-ASCII fullwidth 16·scale from the app's glyph atlas; unknown/invalid draws `?`; ≤512 bytes decoded; clipped-bbox pixel charge. |
| `host.text_width(str, scale)` | **v2 phase 2.** Exact px advance of `host.text2` for centering/wrapping (app-side). |
| `host.sprite(name, x, y, frame, flip_x, scale)` | **v2 phase 3.** Draw declared sprite `name` top-left at `(x, y)`; frame 1..frames (default 1, clamped), flip_x mirrors, integer scale 1/2/3 nearest (clamped), 1-bit alpha, clipped, clipped-bbox pixel charge. |
| `host.sprite_size(name)` | **v2 phase 3.** `w, h, frames`, or `nil` for an undeclared name (loads the sprite). |
| `host.avatar(who, x, feet_y, height_px, action, t[, flip_x[, mood[, prop]]])` | **v2 phase 4, pack beta.28.** Draw a native character (centre-x/`feet_y`, height clamped 32..200, 22 whitelisted actions, app-driven `t` seconds, mood 0/1/2, optional held prop); returns bbox `w, h, anchor_x, anchor_y, anchor_angle` or `nil, err`, draws nothing on error; ≤4 draws/frame, action/prop-aware clipped-bbox pixel charge. |
| `host.avatar_list()` | **v2 phase 4.** Array of `{id=, name=, kind=}` (player, built-ins, SD), capped at 16; `nil, err` without the `"avatar"` feature. |
| `host.avatar_actions()` | **v2, beta.28.** Array of supported action strings; `nil, err` without the `"avatar"` feature, and `nil` itself on ≤beta.27 firmware (capability query / fallback guard). |
| `host.tone(freq_hz, dur_ms)` | Short beep (queue 4). |
| `host.kv_get(key)` | This app's saved string, or `nil`. |
| `host.kv_set(key, value)` | Save a string, namespaced per app. |
| `host.rand(n)` | Random integer in `1..n`. |
| `host.now_ms()` | Monotonic ms **since app open** (earlier wording "since boot" was wrong). Wall-clock time is `host.clock()` (v2). |

Touch (v2): single touch only, no pinch/multitouch. The
Exit rect (84×48 top-right) is filtered in the integrator:
an Exit tap produces no app tap and no touch-down (board
test required; do not rely on LVGL routing alone). Queue +
touch state are cleared on instruction-page dismiss, app
open/close, and quiesce; press-lost/gesture cancels a tap
candidate. Dragging queues both swipe directions and touch
movement; the README tells authors to pick one model per
screen. `buttons()` zones are unchanged.

Clock (v2): multiple returns, no table allocation. `days` +
`sec` (seconds of day) instead of a raw epoch because
int32 wraps in 2038 and float32 integer precision is too
coarse for epoch seconds; both are exact and trivially
diffable: `elapsed = (d2-d1)*86400 + (s2-s1)`. Local time
in the user's picked timezone. `synced=false` means
restored/manual (roughly right, not NTP-verified this
boot); offline-growth apps must tolerate clock jumps both
ways. Read-only: no timezone name, no setting the clock,
no alarm access.

`kv` storage is core-owned (a per-app file on SD the app
never sees a path to), small by design: scores, settings
and saves, not documents. Caps enforced by the core —
v1: 64 keys / 128 B value / ~8 KB total; v2 phase 1 raises
them to 128 keys / 512 B value / 32 KB total; strings only,
coalesced writes. Exceeding them makes `kv_set` fail, not
corrupt. The installed-app scan cap likewise rises in v2
phase 1, from 8 to 16 shown Lua apps.

### Versioning (host_api 2)

- Manifest `"host_api": 2` is the minimum API the app
  needs. Firmware accepts `1 <= host_api <= SUPPORTED`
  (strictness kept: non-integer/duplicate keys refuse).
  V1 apps run unchanged forever; the v1 whitelist is a
  subset. Existing `snake`/`pomodoro` stay `host_api: 1`.
- **No guard-pattern version blur for new capability.**
  Beta.23 `host.swipe` shipped inside v1 with `if
  host.swipe` guards; that was expedient and is now frozen
  history. From v2 on, an app that calls a v2 function
  declares `host_api: 2`, and old firmware refuses it
  plainly instead of half-running it. Guards remain legal
  Lua, but the validator rejects v2 calls
  (`touch`/`tap`/`clock`/`text2`/`text_width`/`sprite`/
  `sprite_size`/`avatar`/`avatar_list`/`avatar_actions`)
  in a
  `host_api: 1` manifest.
- Optional manifest
  `"features": ["touch", "clock", "text2", "sprites",
  "avatar"]`
  is declarative and validator-checked against actual
  `host.*` calls: declared must be a superset of used
  (`touch`/`tap` → `"touch"`, `clock` → `"clock"`,
  `text2`/`text_width` → `"text2"`,
  `sprite`/`sprite_size` → `"sprites"`,
  `avatar`/`avatar_list`/`avatar_actions` → `"avatar"`);
  an unused
  declaration is a warning, not a failure. The firmware
  refuses unknown features plainly — an app must never
  half-run — so firmware without phase 4 (≤beta.26) hides
  an `avatar` app in the Store and refuses its push at the
  manifest gate. The avatar feature is also
  runtime-enforced: all three avatar calls return
  `nil, "avatar feature not declared"` in an app that did
  not declare it, so a hand-copied app cannot list/draw
  characters without the declaration (and its Store
  disclosure chip). The beta.28 pack is the deliberate
  exception to "new capability = new feature": its actions
  are additive strings under the existing `"avatar"`
  feature (a new `"avatar2"` feature would hide fallback
  apps in the Store and multiply feature names per pack),
  so ≤beta.27 firmware runs the app and the app must guard
  with `host.avatar_actions()` — see the beta.28 section.
  `permissions` stays `[]` — v2 adds no
  permission-worthy reach.
- Push path (`file.put_url` kind `app`) applies the same
  manifest gate; a `text2` atlas rides as optional
  `glyphs_url` + required `glyphs_sha256` (both or neither,
  https, ≤64 KiB) and sprites ride as `assets[]` entries
  `{path: "assets/<name>.mspr", url, sha256}` (https, hash
  required, exact declared-set match; glyphs are not an
  `assets[]` entry), each verified and format-gated before
  the same atomic swap. Refusal reasons stay plain strings.

### CJK text (v2 phase 2, beta.25)

Problem: `host.text` is 5×7 ASCII; non-ASCII drew `?`. A
full CJK font in firmware would tax every OTA forever for
partial coverage, and an SD font add-on pack fails
mid-dialogue when absent. Chosen (design §5): **per-app
glyph subset**. The app's strings are known at authoring
time; `apps/tools/make_glyphs.py` scans `main.lua` string
literals (short/long, escapes resolved) plus the manifest
`strings` list (text composed at runtime), extracts the
exact non-ASCII glyph set, and rasterizes
`assets/glyphs.mgly` from a pinned OFL font (Noto Sans CJK
SC by default; `--font` overrides; the tool prints the font
path/index/SHA-256). Missing glyph = validator error at PR
time; unknown codepoint on device draws `?` (fullwidth
cell), each invalid UTF-8 byte (overlong/surrogate/
truncated/stray) draws a halfwidth `?` and resyncs on the
next byte — strict decoder, never reads past the string.

Format v1: 16-byte header (`MGLY`, version 1, 16×16) +
entries sorted strictly by codepoint, each u32 codepoint +
32-byte 1bpp bitmap (36 B/glyph). Resident cap **64 KiB
PSRAM/app** (~1820 glyphs; the `nihao` sample is 57 glyphs /
2068 B, a farm dialogue set ~400 ≈ 14 KiB). The file buffer
is the resident form (binary search in place, no decoded
copy), loaded at open when present, freed on close/quiesce
with the Lua heap — unload-before speak/OTA/install is
unchanged, internal heap untouched. A present-but-corrupt
or oversize atlas refuses the open plainly; an absent atlas
is fine (ASCII-only `text2`). The path is fixed under the
validated app id — the app never names a file, so no
directory escape exists. Sprites (phase 3, below) share the
`assets/` folder and the 512 KiB total-assets cap.

Metrics: scale is an integer multiplier of a 16 px em,
clamped 1..4. ASCII advance 8·scale (halfwidth; the design
sketch said 6·scale, but 5×7 glyphs at that advance beside
16 px CJK were unreadable and off-baseline — halfwidth is
the CJK convention and the built-in glyph is stretched to
5×14 so mixed text shares cap height; flagged for Lin).
Non-ASCII advance 16·scale. `host.text_width` shares the
exact advance math. Wrapping/paging stays app logic.

Install: catalog `files[]` hash-covers the atlas (and now
the manifest too — phase 2 verifies both against `files[]`
when present, plus catalog/manifest feature agreement);
the Store downloads it into the same `.stage-<id>/` and the
whole-directory swap makes it atomic with `main.lua` +
manifest + carried-over `kv`. Push path as above. Atlas
format is validated at install (shared
`muse_lua_glyph_atlas_valid`) and again at open.

Security: the atlas is data-only; the parser is
bounds-checked (exact size, sorted scalar codepoints, cap)
and host-fuzzed (truncations + mutations). No new host
reach: text2 observes nothing, affects only the screen.

### Sprites / assets (v2 phase 3, beta.26)

App-owned art (crops, houses, icons); native character
drawing is phase 4 (below). An app folder
is exactly `manifest.json` + `main.lua` + flat `assets/`
(`glyphs.mgly` and/or `<name>.mspr`); the validator rejects
anything else, including PNGs and nested folders. Manifest
`"assets": ["house", "crop"]` declares the sprite ids
(`[a-z0-9_-]{1,24}`, ≤24, no duplicates — ids, never paths)
and must match the `.mspr` files exactly; the `"sprites"`
feature and a non-empty `assets` list require each other
(runtime, Store/push parser and validator all enforce it).
Names resolve only against the declaration, core maps id →
`assets/<id>.mspr` under the validated app id, so no
directory escape exists to defend.

Format `.mspr` v1, not PNG (no decoder to attack or bloat):
16-byte header (`MSPR`, version, palette count, frames,
frame w/h, reserved), palette of ≤64 RGB565 colors, then
RLE rows for frames stacked vertically — runs of
{count, index} summing to exactly the width, index 255 =
transparent (1-bit alpha, no blending), file ends exactly
after the last row. Caps: frame ≤128×128, ≤16 frames, total
assets (glyphs + sprites) ≤512 KiB per app on SD, decoded
resident ≤256 KiB PSRAM/app separate from the Lua heap
(pixel-index bytes; palettes live in a fixed per-open table
counted in the gate audit; one max sprite is exactly the
cap). `apps/tools/make_sprite.py` converts author PNGs
deterministically (alpha <128 transparent, RGB565
quantization with palette collapse, >64 colors is an error,
never dithering); author PNGs live outside the app folder
(the `farm/` sample's are in `apps/tools/farm-src/`).

Runtime: sprites load lazily on first `host.sprite` /
`host.sprite_size` use (open only stats the declared files
for the total cap), decode fully before any pixel is drawn,
and free on close/quiesce with the heap and atlas —
unload-before speak/OTA/install unchanged, internal heap
untouched. No eviction: a load that would pass the resident
cap is a plain app error, as are an undeclared draw name and
a missing/corrupt declared file (never a partial sprite);
`sprite_size` returns `nil` only for an undeclared name.
Draw charges the clipped bounding box to the pixel budget
like every draw call; frame is 1-based (Lua convention,
clamped), scale integer 1/2/3 nearest (clamped), flip_x
mirrors. UI-deception risk is unchanged in class (already
possible with rects); curated review stands.

Install: catalog `files[]` hash-covers every sprite; the
Store downloads each into the same `.stage-<id>/`
(one buffered file at a time, hash + format gate before it
lands, cancel re-checked between files), checks the
manifest declaration matches the catalog sprite set, then
the whole-directory swap commits atomically with `kv`
carried over — cancel/power-cut safety is the existing
protocol. Unknown `files[]` paths hide the entry. Push:
`assets[]` `{path, url, sha256}` entries as above, each
download capped at the remaining total-assets budget and
shrunk to exact length, installer re-checks format + exact
declared set before staging. Sample: `farm/` (Tiny Farm) is
in the Store catalog as the board-test path for multi-asset
download and the author example, like `nihao` for text2.

Security: assets are data-only, hash-verified at install;
the RLE decoder is bounds-checked and host-fuzzed
(truncations + mutations). No new host reach: sprites
observe nothing, affect only the screen.

### Native characters (v2 phase 4, beta.27)

`host.avatar` draws the user's own characters through the
core Rig2 renderer — player = the selected character,
villagers = built-ins (`mapupu`/`girl`/`ana`/`sketchy`) or
SD characters by id — so a farm/village app gets the real
cast, not shape-drawn stand-ins. The Lua layer owns the
sandbox contract (feature gate, action whitelist, height
clamp 32..200, mood clamp 0..2, ≤4 draws/frame,
clipped-bbox pixel-budget charge, plain `nil, err` failures
that draw nothing: `"bad action"`, `"no character"`,
`"not in cast"`, `"avatar draw cap"`, `"draw budget"`,
`"avatar feature not declared"`, `"outside frame"`;
beta.28 adds `"bad prop"`); the
core provider (`muse_avatar_host.c`) owns character
resolution and pixels. Phase-4 actions: `idle`/`tiptoe`/
`walk`/`wave`/`cheer`/`paw`/`point`/`sidehop`/`dance`/
`sleep` (wave/paw/point are 1.5 s one-shots that clamp to
neutral; the rest loop) — beta.28 adds 12 more, below.
`t` is
app-driven seconds, so dialogue freeze is just not
advancing it. `flip_x` mirrors; alpha composites over the
app framebuffer in call order (painter's algorithm).
Expression rules stay core-enforced: mood bends the pose,
but a no-mouth character (Bangboo) never gains a mouth.

Privacy (design option (b), flagged for Lin): an app
declaring `"avatar"` may call `host.avatar_list()` for
player + built-ins + SD characters by **id + display name
+ kind only**, cap 16 — no paths, no file contents, no
calibration/profile internals. A custom character name
could be personal, so the Store row for an avatar app
carries a "[Uses your characters]" chip before Install,
and the runtime gate above means the disclosure cannot be
bypassed by omitting the declaration. The app cannot
change the selection, settings or token; there is no such
function. An SD character literally id'd `player` is
shadowed by the player role and omitted from the list (it
still appears as `player` when selected). In face-display
mode `player` is still the underlying selected character.

Cast: manifest `"avatar_cast": ["player", "ana", ...]`
(≤4 ids, no duplicates, only with the `avatar` feature)
declares who may appear; it is validated at app open — a
missing cast character refuses the open plainly, never
mid-dialogue — and out-of-cast draws return
`nil, "not in cast"`. The cast is optional: without it,
`who` resolves per call (avatar_list-driven villagers)
and the validator warns, because review then cannot see
exactly who appears. Cast memory cap: distinct SD cast
members' decoded bytes ≤192 KiB (one SD character is at
most 48 KiB, so a full 4-entry SD cast is exactly the
cap); those bytes are already boot-resident — the cap
bounds what one app may pin into its scene, it is not a
new allocation. Character switching re-points the shared
Rig2 engine only (pointer swap + palette remap; SD art is
decoded once at boot, never reloaded per switch). The
provider snapshots the Home selection before an avatar app
runs and restores it on close/quiesce/error, so villagers
never leak into Home. SDF Mapupu (slot 0) has no Rig2
capture, so `player`/`mapupu` draw Chubby Mapupu — the
same fallback the Taiko dancer uses. Sample: `village/`
(Tiny Village) is in the Store catalog: player + villager,
sprites, CJK dialogue, tap to chat/cheer.

Security: no new host reach beyond observing character
id/name/kind (above) and affecting the screen. Avatar
cannot cover Exit (core draws Exit after the app
framebuffer), cannot fake system UI beyond what rects
already allow, and rendering gives no input/state
readback.

### Avatar action pack (beta.28)

Why: the farm/minigame scene needs the character to *do*
things — water, pick/harvest, bonk, sit-fish first — with
the real cast, not app-drawn stand-ins. All 12 new actions
are pose-table cases over the existing Rig2 vocabulary
(no new engine fields, no allocation): `water`, `pick`,
`plant`, `shake`, `bonk`, `throw`, `stir`, `cast`, `fish`,
`sit`, `carry`, `talk`, additive under host_api 2 and the
same `"avatar"` feature — no host_api 3, no manifest
change, Store chip unchanged. The v2 whitelist becomes
exactly 25 names with `host.avatar_actions` (below).
One-shots clamp to a neutral hold at their duration and
never wrap (`t` beyond = hold): wave/paw/point 1.5 s,
pick 1.4 s, plant 1.2 s, bonk 0.7 s, throw 0.8 s, cast
0.9 s; the rest loop or hold, so apps schedule game state
on those durations. `pick`'s crop appears at the lift
phase, `plant`'s seed disappears after planting,
`throw`'s item is visible until release then gone (the
app's projectile takes over from the anchor). `talk` owns
`mouth_open`; mood still bends the pose, and a no-mouth
character never gains a mouth in any action.

Rig limits shape the pack, decision-first: **no leg
articulation** (feet only lift ≤5 rig px, root planted),
so true sit and lie-down are impossible without engine
root-rotation work. `sit`/`fish` are faked — sink +
squash + dangling feet over an app-drawn chair/dock, with
`feet_y` defined as the seat contact line and the app
drawing the seat before the avatar (painter order);
`sleep` stays the droop + closed eyes and the app draws
"Zzz". Arms are single-piece rotations (no elbow), so
stir/throw/cast read through arm + prop angle and body
sway, and two-paw grips are approximate. Deep bends
(pick/plant) are capped by flattened-art census (interior
gaps under arms/cheeks), not by math — pose depths tune
to pass census on flattened art rather than waiting for
the multi-layer engine decision.

Props: optional 9th argument. Absent/`nil` = action
default (water→can, pick→crop, plant→seed, bonk→hammer,
throw→item, stir→spoon, cast/fish→rod, carry→bucket,
others none); `""` = empty paws. The core catalog
`can`/`hammer`/`rod`/`bucket`/`spoon`/`seed`/`crop`/`item`
is drawn in framebuffer space with fixed colours (a
character-palette template could not guarantee a blue can
for every character; dance's basketball is the precedent).
`"sprite:<name>"` holds an app mspr asset instead (needs
the `"sprites"` feature + manifest `assets` declaration;
grip = sprite centre-bottom, scaled to fit 0.55×height
max dimension, rotated by the anchor angle, frame 1), so
crop variants live in the app, not the core catalog.
Unknown prop = `nil, "bad prop"`, draws nothing — same
fail-plain contract as a bad action. Prop extent is
capped at ≤1.2×height; the composite bbox becomes
action/prop-aware (rod/hammer/carry exceed the old fixed
bbox) and the pixel charge is the clipped expanded bbox,
while the beta.27 actions with no prop keep a
byte-identical bbox (regression census). Draw cap stays
4/frame; the prop is inside the same charge — no free
pixels.

Anchors: returns extend from `w, h` to `w, h, anchor_x,
anchor_y, anchor_angle` (backward compatible in Lua).
Anchor = prop tip/spout/rod-tip in framebuffer coords,
the paw when there is no prop or it is hidden, `flip_x`
already applied; `anchor_angle` is radians in screen
coords (0 = right, positive clockwise, y down). Apps use
it for droplets, fishing line, projectile handoff,
sparkles — effects stay app-side, the core only reports
where the paw/prop is.

Capability query: `host.avatar_actions()` returns the
supported action strings, gated by the `"avatar"` feature
like `avatar_list` (`nil, err` without it). On ≤beta.27
firmware the function itself is `nil` and a beta.28 action
returns `nil, "bad action"` drawing nothing — an unguarded
farm app would show an invisible player, so apps guard
once at open and fall back (e.g. water→paw); the author
README carries the snippet. The validator literal-checks
actions against the full 22 and warns when a literal
beta.28 action appears with no `avatar_actions` reference
in the source (it cannot prove the guard — same honesty
level as the dynamic-who warning), and literal-checks
props (core names / `""` / declared `sprite:<name>`;
dynamic prop warns).

Security: unchanged. No network/file/settings/token/
send-to-Muse route is added; single touch only; props
and sprite props are data the app already declared;
anchors report only the app's own draw geometry.

### The two risks, and how v1 blocks them

The risks Lin named on 2026-12-24, stated plainly:

- **Token leak** — blocked by absence: v1/v2 give apps **no
  network API at all** and no way to read files, NVS or
  settings. There is simply no host function that can reach
  the pairing token. The validator additionally rejects
  `io`, `os`, `load`, `require` etc. before an app can
  merge, but the sandbox (libraries never loaded) is the
  enforcement; the validator is a lint.
- **App secretly messaging Muse** — same answer: no send
  function exists in the whitelist. An app can only draw,
  read buttons, beep, and save its own small key-values.

**Residual risk:** Lua runs in the firmware's address
space, so a sandbox or interpreter bug could in theory
escape it. The layers that make this acceptable for a
curated group are PR review of readable source, the
validator, and the small host surface. WASM would give a
stronger boundary and is the right answer if apps ever
become public and uncurated; for the curated folder +
own-Muse push, Lua's readability wins. Never ship both
runtimes. An own-Muse-pushed app is the user's own agent's
code, but it runs under the identical sandbox — push is a
delivery route, not a privilege.

## Install atomicity

Reuses the beta.15 add-on / `file.put_url` machinery
(streaming download, digest verify, atomic commit); this is
assembly, not new machinery.

- Store install downloads `manifest.json` + `main.lua`
  (+ `assets/glyphs.mgly` and every `assets/<name>.mspr`
  when catalogued, phases 2–3) to a temp dir on SD, checks
  size + SHA-256 of each file
  against the catalog `files[]` entries (v1 fields for
  `main.lua` on old firmware), validates the atlas/sprite
  formats, checks `host_api` ≤ supported and
  manifest id/version/features/assets == catalog, then
  renames into
  `/apps/<id>/`. Any failure or cancel installs nothing and
  leaves a previously installed version untouched and
  runnable. Power loss mid-install likewise leaves either
  the old version or nothing — never a half app in the grid
  (the grid scan requires a valid manifest + `main.lua`).
- Update is install-over: old version kept until the new
  one verifies and commits. `kv` state survives update.
  Remove deletes `/apps/<id>/` including `kv`, after a
  confirm step.
- Own-Muse push: `file.put_url` gains kind `"app"`. The
  url is `main.lua` itself (<=256 KiB source) and the
  manifest rides inline as a JSON object (beta.16 as
  shipped). The
  gadget applies the same manifest/size/`host_api` checks
  and the same atomic commit as a Store install; the
  on-device forbidden-global scan is **not** repeated as a
  security claim — the sandbox enforces it. `select: true`
  opens the app after install (hot-reload: if that app is
  running, it is unloaded, replaced, and reopened).
  `file.put_url` kind `app` can write only under
  `/apps/<id>/`; it cannot touch firmware partitions, the
  token, settings, or other apps' folders.

## Remote open/close/list (beta.17)

Beta.16 shipped push-install but `select: true` could not
open: `muse_apps_open` is LVGL-task-only and the install
worker is not that task, so it reported `selected: false`
with a note (Lin hit this pushing Snow Globe, 2026-12-24,
and asked for remote open in the next beta).

Beta.17 wires it through a one-slot mailbox in
`muse_apps.c`: worker tasks post open/close/list via
`muse_apps_remote_open/close/list`, `muse_apps_tick()`
executes in the LVGL task that owns LVGL + the Lua
runtime, and the caller blocks (bounded ~5 s) for the
result — the same cross-task shape as
`muse_lua_app_quiesce()`. A concurrent request is
refused busy; a request the tick never picks up times
out and is dropped, never executed late.

- `file.put_url` kind `app` + `select: true` now opens
  the app full-screen after install; `selected: true`
  means it is actually on screen. If that app was
  already running it is closed first, so select is a
  hot reload of the just-installed source. A busy
  refusal (speaking / add-on / Store / OTA) reports
  `selected: false` + plain `select_note`; the install
  still lands in the grid.
- New `app` command: `{action: "open", id}` opens an
  installed app (wakes the screen, replaces whatever
  app is up), `{action: "close"}` closes whatever app
  is up, `{action: "list"}` rescans the SD card and
  returns installed apps + which is running.
- Remote open reuses `open_lua_app`'s busy rules, so it
  can never fight PicoTTS/OTA/Store for memory or the
  card, and quiesce (speak/OTA) still unloads a
  remotely-opened app exactly like a tapped one. Apps
  gain no new host function; this is Muse-side control
  of the grid, not app capability.

## Hardening fixes (beta.18)

From the beta.17 system audit; no host-API change:

- **Hot-reload running replace actually works.** Pushing or
  Store-installing the app that is currently running closes
  it before install and reopens it after (select or not);
  if the install fails the old version is reopened. A
  *different* running app still refuses busy. (Beta.17
  closed it only after install, but the installer refused
  busy with any app open, so replacing a running app
  failed.) Remove of the running app quiesces it first.
- **Draw pixel budget.** Each frame is charged the clipped
  bounding-box area of its draw calls, capped at 4 full
  screens (307,200 px); excess calls are dropped, not
  queued. Circle/line/text clip before looping, so huge
  coordinates cannot make one call loop unboundedly.
- **Task watchdog.** The ESP task watchdog is compiled in
  (runtime-init, 3 s, panic) and the calling task
  subscribes only around Lua load/frame/close, so a native
  hang inside the runtime reboots instead of wedging.
  Idle tasks are not subscribed.
- **`kv` writes coalesce.** `kv_set` updates memory at
  once; the SD rewrite happens at most once per 250 ms
  (flushed at frame end when due, always on close), so a
  kv-spamming app cannot wear or stall on the card.
  Unchanged values and deleting an absent key are no-ops.
- **`kv` survives update for real.** The installer copies
  the installed `kv.txt` into staging before the directory
  swap (oversize/unloadable kv is skipped, a real copy
  failure aborts the install). This makes the R5/`kv`
  survives-update promise above true on the push path too.
- **Manifest checks are uniform.** Runtime scan/open now
  enforce what Store/push already did: `host_api` exactly
  1 (1.5 refuses; v2 phase 1 widens this to 1-or-2 with the
  same strictness), `permissions` absent-or-`[]`, `entry`
  absent-or-`"main.lua"`, with a strict top-level scan so
  a description cannot fake a key and duplicates refuse.
  A hand-copied SD app gets no weaker gate.
- **Unload-before completed** (see addons.md/ota-update.md):
  `audio.play_data`/`play_url`/`speak` quiesce a running
  app after validation (a refused clip does not kill the
  app); add-on install/remove quiesce Lua and refuse
  `store_busy` during a Store job; OTA check/install
  refuse while an add-on/Store install runs.

Board checks owed (beta.18): hot-reload of the running
app on device (push + Store), draw-budget visual check,
kv survival across a real Store update, clip/add-on/OTA
refusals with an app open, watchdog panic path.

## OOM / perf notes

- Bakeoff numbers (2026-12-24, to confirm on board): Lua
  runtime +85,612 B firmware against 716,800 B OTA slot
  headroom in beta.15 (~631 KB remains); sample-app heap
  peak ~45 KB against the 256 KiB cap.
- The 256 KiB heap cap is a worst case the publish gate
  must budget as fully allocated, concurrently with the
  Apps grid and framebuffer, and the unload-before rule is
  what keeps it from ever coinciding with PicoTTS, OTA
  parsing, or an install download. OTA check after running
  an app at its cap is a required gate/board check, per
  versioning.md.
- `lua_close` on exit must return the whole heap; a leak
  across open/close cycles is a release blocker (check
  health PSRAM free + largest block before/after repeated
  open/close on board).

## Requirements

- R1. Apps are data, not firmware: nothing under repo
  `apps/` is compiled in, and adding/removing an app never
  needs an OTA.
- R2. Store card in the Apps grid; installed Lua apps appear
  as normal cards (name from manifest) beside built-ins;
  only installed apps are listed (apps.md R11).
- R3. Host API v1/v2 is exactly the whitelist above. No
  network, file, settings, token, or send-to-Muse function
  exists in either, and `permissions` in every manifest
  is `[]`.
- R4. Heap cap 256 KiB and per-call instruction budget,
  both fail-closed to the Apps grid with a plain reason.
- R5. Unload before speak / OTA / add-on install / file
  install; no auto-resume; `kv` survives.
- R6. Install/update atomicity as above; failure leaves
  prior state untouched; verify is size + SHA-256 against
  the catalog (Store) or the invoke's digest (push).
- R7. `file.put_url` kind `"app"` writes only
  `/apps/<id>/`, same checks and sandbox as Store apps.
- R8. Exit/BOOT always work; an app cannot block, hide, or
  delay them beyond one frame budget.
- R9. Versioning: `host_api` 1-or-2 is the minimum API the
  app needs; v2 calls in a v1 manifest are rejected by the
  validator (no guard-pattern blur), `features[]` declares
  a superset of used features, and catalog v2 keeps the v1
  `size`/`sha256` fields so old Stores keep rendering and
  refuse v2 apps plainly.
- R10. V2 phase 1 caps: `kv` 128 keys / 512 B value /
  32 KB, installed-app scan shows 16; single touch only,
  stated decision-first in the author README.
- R11. V2 phase 3 sprite caps: ≤24 declared ids, frame
  ≤128×128, ≤16 frames, palette ≤64, total assets ≤512 KiB,
  decoded resident ≤256 KiB lazy/no-eviction; declared set
  == files == catalog/push set at every gate.
- R12. V2 phase 4 avatar caps: height 32..200, ≤4 avatar
  draws/frame, cast ≤4 ids / ≤192 KiB distinct SD decoded
  bytes, list ≤16 id/name/kind only, feature declared or
  all avatar calls refuse; Home selection restored on
  close/quiesce/error.
- R13. Beta.28 action pack: 22 actions additive under
  host_api 2 / `"avatar"` (whitelist exactly 25), one-shot
  durations clamp to neutral hold, prop catalog +
  `sprite:<name>` with `nil, "bad prop"` on unknown,
  anchor returns flip-applied, prop extent ≤1.2×height
  inside the same clipped-bbox charge and 4-draw cap,
  beta.27 no-prop bbox byte-identical; ≤beta.27 fallback
  is the app's `host.avatar_actions()` guard, validator
  warns when it is missing.

## Invariants

- I1. An app can observe only: button state, `now_ms`,
  `rand`, and its own `kv` (v2 adds: single-touch
  coordinates/taps, wall-clock time, and — only under the
  declared `avatar` feature — character id/name/kind;
  text2/sprites observe nothing). It can affect
  only: the screen, the beeper, and its own `kv`.
- I2. No app code runs during OTA, speech, or any install.
- I3. The Apps grid never shows an app whose manifest +
  `main.lua` are not both present and valid.
- I4. Catalog entries are generated by
  `apps/tools/validate_apps.py` from the merged source;
  the gadget trusts an app exactly as far as its catalog
  hash + PR review, no further.

## Tests

- Validator: sample apps (`pomodoro`, `snake`, both
  `host_api: 1`) pass and generate the catalog; a test app
  using `io.open` on a token path plus a made-up
  `host.send_to_muse` is rejected and the catalog is left
  untouched. `--check` fails on a stale catalog. V2 cases:
  `host.touch`/`tap`/`clock` in a `host_api: 1` manifest
  rejected (guarded or not); used-but-undeclared feature
  rejected; declared-but-unused feature warns; avatar
  cast/action literal checks (cast without feature,
  duplicate/overlong/5-entry cast, literal who outside the
  cast, unknown action rejected; no-cast and
  dynamic-who warn); beta.28 validator cases (all 22
  actions accepted, `avatar_actions` feature mapping —
  v1 manifest and undeclared feature rejected — bad prop
  literal rejected listing the catalog, `sprite:` prop
  declared ok / undeclared or no-`sprites`-feature
  rejected, beta.28 action without an `avatar_actions`
  reference warns and with the guard does not); sprite
  declared/file mismatch,
  corrupt `.mspr`, total-assets cap and literal undeclared
  draw names rejected; `host_api: 3`,
  non-integer and duplicate-key manifests rejected; catalog
  v2 entries carry `host_api`/`features`/`files[]` plus the
  v1 `size`/`sha256`.
- Host tests: sandbox global set (no `io`/`os`/`load`…),
  heap-cap kill, instruction-budget kill, `kv` namespace
  isolation + caps, manifest/`host_api` rejection (1/2/3
  matrix), install atomicity (cancel/fail/power-cut leave
  prior version), push kind `app` path confinement. V2
  phase 1 adds: touch/tap queue + Exit-rect filter, clock
  nil/synced/jump handling, catalog v2 + old-firmware
  refusal simulation. Beta.28 adds: action whitelist +
  one-shot clamp, bad action/prop draw nothing, anchor
  flip/angle, action/prop-aware bbox charge with beta.27
  no-prop bbox byte-identical, `avatar_actions` feature
  gate, real-renderer census/contact sheets for all 22
  actions × Ana/Bangboo/SD fixture (no-mouth check,
  restore byte-identical). Phase 4 adds: avatar
  action/cast/missing-character/feature-gate/draw-cap/
  selection-restore checks against a fake provider, plus a
  real-renderer harness (actual Rig2 engine + Bangboo
  `.mchar` fixture: pixel/action/flip/mood/no-mouth/census/
  switch and frame cost, Tiny Village verbatim).

## Board checks owed (beta.17 additions)

OTA beta.16->beta.17 sticks; push kind `app` select:true
opens on screen (selected:true), hot-reload of the
running app shows new source; `app` open/close/list
round-trip (open wakes screen, close returns to grid,
list shows running); remote open refused plainly while
speaking and during OTA check; speak after remote open
unloads app, no OOM; health PSRAM before/after remote
open/close cycles.

## Board checks owed (beta.16)

Store fetch over real Wi-Fi (list, install, update, remove,
offline error + Retry, installed apps still run offline);
pomodoro + snake playable at 320×240 (buttons, tone, `kv`
best-score/cycles survive reboot and update); runaway-loop
and heap-bomb test apps killed to the grid with a plain
reason, gadget responsive after; unload-before speak (app
running → voice turn speaks, app gone, no OOM), OTA check +
install immediately after running an app at cap; health
PSRAM free/largest before/during/after app run and across
repeated open/close; own-Muse push kind `app` install +
`select` open + hot-reload of the running app; cancel and
power-cut mid-install leave prior version; layout of Store
list and app cards at 320×240.

## Board checks owed (beta.28)

OTA to beta.28 sticks/no rollback; farm-scene fps feel
(player + villagers + props at 4 draws/frame), PSRAM /
internal-heap before/after avatar-app open/close cycles,
Home unchanged after close; sit/fish seat-line look per
character, pick/plant bend census on device art, prop
colours/anchors (droplets from spout, rod tip) and flip;
a beta.27 gadget running a guarded beta.28-action app
falls back (no invisible player). Publish gate (OTA +
OOM/memory/perf) and Lin's go per release, as always.

## Non-goals / future

No permissions system until a host function exists that
needs one (network would be the first, and it needs its
own design + explicit per-app consent UI, not a manifest
flag alone). No utility-pane/character-embedded Lua apps
(full screen only). No bytecode, no native code, no second
runtime. Avatar non-goals: no lie-down pose and no leg
articulation (true sit/lie would need engine root
rotation, with census/gap risk on every character — not
in the beta.28 pack; `sleep` stays droop + app "Zzz",
`sit`/`fish` stay faked), no app-defined poses, no
two-handed grip guarantee. If the folder ever
opens to uncurated
public submission, re-evaluate WASM before widening the
host API.


## Beta.23: swipe steering + instruction page (2026-12-25)

Lin: Snake's touch zones cover the playfield, and no game
explained its controls. Two core changes, no sandbox change:

- `host.swipe()` (above). Snake 0.2.0 steers by slide only,
  queues two turns, tap does not pause; older firmware falls
  back to zone arrows (`host.swipe and ...` guard).
- Manifest `instructions` (<=240 chars, <=5 lines) is shown by
  the core on a full-screen How-to-play page at every fresh
  open (tap to start, game tick/input held, Exit visible).
  Apps without it get a generic touch-zone page. Resume from
  minimize skips it. Native FULL apps carry the same text in
  their descriptor (`.instructions`); utility menus
  (Customize/Store/Radio) and alarm/autopilot auto-opens skip
  the page. See apps.md R17.
