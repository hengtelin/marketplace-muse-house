# Lua apps (repo `apps/` folder + on-gadget Store)

Status: designed for v1.6.2-beta.16, remote open beta.17,
hardening fixes beta.18 (beta prereleases; stable Latest
stays v1.6.1), board checks owed (below). `host_api` v2
phase 1 (touch coordinates + wall clock, kv/scan cap raises,
catalog v2) is specified in "Host API v2 phase 1" below; the
validator, catalog format and author docs for it land ahead
of / with its firmware beta, which still needs its publish
gate, Lin's go, and board checks — nothing in this section
claims v2 is board-verified.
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
| Text ASCII-only, no sprite/asset files in phase 1 | CJK (`text2`) and sprites are later v2 phases; until then shapes + ASCII text, exactly two files per app. |
| Scan shows ≤8 installed Lua apps | Raised to 16 in v2 phase 1 (grid paging already exists). |

What v2 phase 1 fixes: touch coordinates and wall clock.
Later phases (own betas, not phase 1): CJK text, sprites /
assets, native character drawing (`host.avatar`).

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
  `files: [{path, size, sha256}]` covering `manifest.json`
  and `main.lua` (and, in the later sprites phase, every
  asset), **plus the v1 `size`/`sha256` fields** (of
  `main.lua`) so an old Store's list rendering does not
  break on a v2 catalog. Generated by the validator, never
  hand-edited; CI runs the validator with `--check` so a
  stale catalog fails the PR.
- Old firmware safety: a beta.16–23 Store parses the v2
  catalog, downloads manifest + `main.lua` only, and its
  manifest parse already refuses a `host_api` newer than
  supported ("app needs a newer firmware"), so a v2 app
  cannot half-install on old firmware; worst case is a
  plain refusal. Firmware without the Lua runtime ignores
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

### Host API v1 + v2 phase 1 (complete whitelist)

Everything an app can do goes through the `host` table.
This list is complete — if a function is not here, it does
not exist, and the validator rejects any other `host.*`
call before merge. Rows marked **v2** exist only for apps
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
  (`touch`/`tap`/`clock`) in a `host_api: 1` manifest.
- Optional manifest `"features": ["touch", "clock", …]` is
  declarative and validator-checked against actual
  `host.*` calls: declared must be a superset of used
  (`touch`/`tap` → `"touch"`, `clock` → `"clock"`); an
  unused declaration is a warning, not a failure. Future
  names `"sprites"`, `"text2"`, `"avatar"` are recognized
  now (no host calls yet, so declaring one warns as
  unused) so the format does not change when those phases
  land. The Store can show feature chips; `permissions`
  stays `[]` — v2 adds no permission-worthy reach.
- Push path (`file.put_url` kind `app`) applies the same
  manifest gate; refusal reasons stay plain strings.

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

- Store install downloads `manifest.json` + `main.lua` to a
  temp dir on SD, checks size + SHA-256 of each file
  against the catalog `files[]` entries (v1 fields for
  `main.lua` on old firmware), checks `host_api` ≤
  supported and
  manifest id == catalog id, then renames into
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

## Invariants

- I1. An app can observe only: button state, `now_ms`,
  `rand`, and its own `kv` (v2 adds: single-touch
  coordinates/taps and wall-clock time). It can affect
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
  rejected; declared-but-unused feature warns (including
  future `sprites`/`text2`/`avatar`); `host_api: 3`,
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
  refusal simulation.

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

## Non-goals / future

No permissions system until a host function exists that
needs one (network would be the first, and it needs its
own design + explicit per-app consent UI, not a manifest
flag alone). No utility-pane/character-embedded Lua apps
(full screen only). No bytecode, no native code, no second
runtime. Later v2 phases — CJK `text2`, sprites/assets,
`host.avatar` native character drawing — are recognized in
the `features` enum only; each is its own beta with the
publish gate and Lin's go, and none of their host calls
exist in phase 1. If the folder ever opens to uncurated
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
