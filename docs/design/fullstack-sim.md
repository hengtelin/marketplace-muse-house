# Full-Stack Simulator (Tier 1)

Version 2026-12-31. Built on Lin's go (2026-12-31) after an
adopt-vs-build evaluation of Caldis/esp-harness (MIT), the LVGL PC
template, the ESP-IDF Linux target and Wokwi: **extend the in-tree
`esp32/simulator`, adopt no external framework, borrow patterns
only** (structured per-op JSON state, golden screenshots beside
state assertions). esp-harness simulates its own scene framework,
not a foreign shell; the IDF Linux target is experimental with a
real-time clock; Wokwi is hosted/proprietary with no ES3C28P part.
The page/visibility semantics under test are this firmware's, so
the simulator compiles the production shell itself.

## Requirements

- **R1 — Same plan, sim first, then HIL.** A plan is HIL console
  text (`hil.page=2`, `hil.open=store`, `hil.tap=226,128`, …)
  executed through the production parser
  (`muse_input_console_command`, the serial task's own entry), so
  one plan means the same thing in sim and on the board. Sim-only
  ops: `advance=MS`, `wait_idle`, `state`.
- **R2 — Production shell, leaf shims.** `muse_ui`, `muse_apps`,
  `muse_store`, `muse_lua_app` and the vendored Lua 5.4 compile
  unchanged (ES3C28P 320×240 profile, `CONFIG_MUSE_HIL_TEST=1`).
  Only leaf services are shimmed: FreeRTOS tasks on pthreads,
  file-backed NVS, a sandbox SD root (`MUSE_SD_ROOT`, default
  `/sdcard` on device), fixture HTTP (catalog/app files from a
  local tree mirroring the repo layout; no sockets), and the
  virtual clock. Audio/BLE/Link/OTA/radio/settings-UI/menu report
  healthy idle state so mutual-exclusion branches run for real.
- **R3 — Evidence per step.** Every op settles the virtual clock,
  then records a screenshot (`stepNN.ppm`) and one JSON state line
  (`page`, `on_face`, `app_open`, `app_visible`, `store_busy`,
  `store_generation`, installed apps with version + `kv.txt`).
- **R4 — Deterministic time.** Virtual time advances only for a
  running op (bounded budget), an explicit `advance=`, `wait_idle`
  or the per-step settle. Timing oracles (the 4 s delete-arm
  window, both sides) measure plan time, not host speed.
- **R5 — Hermetic fixtures.** The acceptance driver generates the
  catalog/manifest with correct sizes and SHA-256 at run time;
  hashes are never committed stale. `MUSE_SIM_HTTP_OFFLINE=1`
  also drops the Wi-Fi stub, so the Store's offline refusal path
  runs for real.

## Invariants

- **I1 — Open is not visible (r1 incident).** `hil.open=store`
  without `hil.page=2` leaves the utility app open but not
  visible; taps land on the face tile and nothing installs. A
  plan that forgets the page step must fail in sim, in seconds,
  instead of on the board. Origin: Store HIL r1, 2026-12-31.
- **I2 — Store lifecycle oracles.** Fresh install logs
  `installed … replaced=0`; update logs `replaced=1` and preserves
  `kv.txt`; delete needs two trash taps inside the arm window
  (log `remove … existed=1 gone=1`); an expired arm re-arms and
  deletes nothing; reinstall starts with fresh kv.
- **I3 — Sim PASS earns HIL dispatch only.** Host evidence never
  counts as board pass. Heap/frame floors (steady ≥16K/8K, frame
  p95 ≤60 ms) remain board-judged and are never lowered; host
  heap numbers are meaningless and must not be quoted.
- **I4 — No drift model.** The shell is never re-modelled in
  Python; if a behaviour matters, the production C runs. Stubs
  are leaf services only, and every stubbed surface is listed
  under Limits below.
- **I5 — Firmware defaults unchanged.** The production seams are
  additive: `MUSE_SD_ROOT` defaults to `/sdcard`,
  `muse_input_console_command` is unused on device,
  `muse_ui_current_page` is a read-only cache. Bench/HIL builds
  stay private; no token ever enters a fixture or plan.

## Tests

Acceptance driver (29 oracles, 6 scenarios: missing-page2,
fresh install, update/delete/reinstall lifecycle, delete-arm
expiry, offline, Lua consent→open→kv→close):

```sh
cmake -S esp32/simulator -B /tmp/simbuild
cmake --build /tmp/simbuild --target muse_fullstack_sim
python3 esp32/simulator/fullstack/tests/test_fullstack_sim.py \
    --binary /tmp/simbuild/muse_fullstack_sim
# or: ctest --test-dir /tmp/simbuild -R muse_fullstack_sim_acceptance
```

Verified 2026-12-31: 29/29 oracles pass; CTest entry passes;
screenshots inspected (Home face, Store list/install/open states,
offline Retry, consent page). The missing-page2 scenario asserts
`page=1`, `app_visible=false`, nothing installed after the
install-coordinate tap — the r1 failure reproduced as a failing
oracle for the wrong plan and a passing one for the right plan.

## Limits (honest scope)

- Registry is Customize + Store + Clock (real native apps);
  Radio/Mario/Raiden/Taiko/Flappy are not compiled, so Apps-grid
  contents differ from the board. Store semantics are identical.
- Settings UI and SD-music tiles are placeholders; avatar
  cycle/rig builders are stubbed (avatar/background install still
  commits files through the real installers; hot-add into the
  live character registry is not modelled).
- cJSON is a documented minimal subset, not production cJSON;
  Store validation logic above it is production code.
- NVS commit persists on every set (stronger than device, never
  weaker for tests). SD is a plain directory: no FAT wear,
  timing or card-removal behaviour. HTTP is fixture files: no
  TLS, redirects or network failure modes beyond offline/404.
- The pre-existing Watcher simulator target does not build
  against current firmware (missing `esp_random.h`, unstubbed
  `muse_apps_*` references); it is untouched by this work and
  needs its own repair or retirement decision. `lv_conf.h` gained
  `LV_USE_FLEX/GRID` + Montserrat 12, without which no simulator
  target links.
