# Muse Gadget — Fixed Per-Release Regression Suite

Version 2026-12-31.3. Approved by Lin 2026-12-31: every major beta runs
this whole suite, in order, before anyone asks Lin to publish.

## Publish gate (hard rules)

- Suite green — every step passed, or an explicit Lin waiver recorded
  per step — before asking Lin to publish. No silent skips.
- HIL pass is **not** publish authorization. Publishing is Lin's call.
- Floors/caps never lowered to pass: steady internal heap ≥16K free,
  largest block ≥8K, frame p95 ≤60ms. OTA check+download transient is
  judged explicitly (reported, must complete/recover), never silently
  ignored and never judged by steady floors.
- One board, one HIL test at a time, queue order. Dependents never
  advance past a failed/unverified step. Classify every failure before
  re-dispatch (compile timeout / task too long / environment /
  infra-race / checker / firmware / perf-heap / blocked-on-Lin).
- Fresh HIL id per retest; never resend an executed/expired id.
  Assets-first: private HIL release verified before task.json push.
- Test-hook (bench) firmware only to private HIL repo
  `hengtelin/muse-gadget-hil`; never publish bench, never include
  Lin's token. GitHub uploads English only.
- Repo writer split: Gadget Dev delivers packages+hashes to workspace
  and owns public repo; Gadget Test writes private HIL repo and owns
  queue/heartbeat/verdicts.
- **Open is not entered; entered is not playing (2026-12-31,
  two incidents):** (1) a Market Farm soak opened the app, never
  tapped PLAY, and sat on the core instruction/Tap-to-start page
  for 10 minutes while every op check passed. (2) The retest
  tapped AUTO coordinates while still on the instruction page;
  that tap acted as tap-to-start and the board sat on the app
  title (PLAY/AUTO) page for the whole soak — title is not the
  instruction page, so gate (1) passed it. App entry/soak tasks
  therefore need **three evidences; missing any one = void run,
  never a pass**:
  1. **Entry sequence** — declared taps in order (dismiss
     instruction page, then PLAY/AUTO), each tap followed by a
     screenshot before the next tap; every screenshot after the
     last tap is not the instruction page (checker decodes SNAP
     dumps); `state` after the last tap reports
     app_open+app_visible. `open=` alone proves nothing.
  2. **Motion** — `expect_motion=true`, mandatory and never
     waivable for in_app soaks (`capture_s>=300`): at least 2
     screenshots after the last tap differ by >2% of pixels
     (>500px). Gameplay/AUTO moves; a static title/menu fails.
     Measured after the last tap so the title-to-world
     transition cannot count as motion. Ops run ~4s apart and
     screenshots carry no timestamps, so space motion
     screenshots with filler ops (heap/perf/state) — back-to-back
     shots of a slow scene can false-fail (void + retest, the
     safe direction).
  3. **Mode marker** — `expect_log_regex` matching an app/
     firmware mode line after the last tap, **or**
     `log_marker_waiver` stating why the app emits none (Market
     Farm today: state reply carries only app_open/app_visible,
     Lua emits no mode line — motion is the substitute evidence;
     adding a serial mode marker to the app is the preferred
     long-term fix). Declaring neither, or both, is rejected at
     authoring; a declared marker that never appears fails.
  Any long app capture (`open=<app>` + `capture_s>=300`) without
  `expect_screen=in_app` + motion + marker/waiver is rejected
  before it reaches the board. Limit: an animated title screen
  could pass motion; marker/waiver declaration plus human
  screenshot inspection remain the backstop.
- **Simulation pre-run before board dispatch (Lin, 2026-12-31):**
  before any board HIL app task is dispatched, run the same tap
  sequence in the app's internal simulation first and record
  evidence that the target mode is reached (asserted app state,
  e.g. screen=world + auto=true, plus screenshot). No sim pass,
  no board task. Motivation: both soak incidents above were
  entry-path errors a sim run would have caught in seconds
  instead of a 10-minute board soak judged on the wrong screen.
  Boundary: the sim starts at the app title screen; the core
  instruction/Tap-to-start page is firmware, not in the sim, so
  the board sequence must prepend the tap-to-start step the sim
  cannot validate — sim validates app-internal steps only, and
  the three-evidences gate above still judges the board run.
  Tier 1 full-stack sim (2026-12-31, [fullstack-sim.md](fullstack-sim.md)):
  the production shell (Apps/Store/Lua) on the host at 320x240,
  running the same HIL plan text before board dispatch, with a
  screenshot + state JSON per step. The missing-page=2 Store plan
  fails there (`app_visible=false`, nothing installs) instead of
  on the board. Sim PASS earns HIL dispatch only, never board pass.
  Reference: `sim_prerun_market_farm.py` (title -> AUTO 224,168
  -> world+auto; title -> PLAY 96,168 -> howto -> START 160,192
  -> world; evidence in `sim-prerun-evidence/`).
- Host/simulation evidence never counts as board pass. Rendering
  previews/judging use real firmware rendering; layered preview is
  supplementary only.

## Foundation interface (Lin, 2026-12-31)

Firmware eval is the system-level foundation/framework. A specific
eval — game eval is the first consumer — is a system built on that
foundation, not a parallel one. The split:

**Foundation provides (generic, consumer-independent):**

- **Queue** — one board, one test at a time, strict order,
  dependents never advance past a failed/unverified step; fresh id
  per retest, executed ids never resent; assets-first delivery;
  heartbeat with idle escalation and visible pings.
- **One-approval batching** — multi-file GitHub writes land as one
  commit / one approval; a whole fixed suite is pushed in one
  operation; stop-on-fail halts later steps with explicit skipped
  results.
- **Screenshot state judging** — checker decodes SNAP dumps and
  classifies screens (core instruction page vs in-app), including
  the three-evidence rule: entry sequence with a screenshot after
  each tap, motion (>2% pixel diff after the last tap, mandatory
  for app soaks), mode marker or recorded waiver. Missing
  evidence = void run, never a pass.
- **Tap execution** — declared ops (open/tap/state/screenshot/…)
  run on the board in order; authoring validation rejects
  malformed or under-evidenced tasks before they reach the board.
- **Heap/frame sampling** — steady floors/caps (heap ≥16K/8K,
  frame p95 ≤60ms, never lowered), per-phase scoping, explicit
  transient judging for OTA check/download windows.
- **Failure classification** — every failure classified before any
  re-dispatch (compile timeout / task too long / environment /
  infra-race / checker / firmware / perf-heap / blocked-on-Lin);
  no unchanged re-dispatch of a failed task.
- **Defect ledger** — incidents become named checks/detectors
  (e.g. the two 2026-12-31 wrong-screen soaks became the
  three-evidence gate); a check that cannot fail on the real
  defect is decoration and is recorded as such.
- **Build-hash-bound evidence** — every result is bound to exact
  package hashes/sizes, app_desc version, bench/normal markers
  (@hil>0 / @hil=0, mgst_=0); evidence from one build never
  counts for another.

**Consumer supplies (the interface inputs):**

1. **Action plan** — the ordered steps to execute: taps with
   coordinates, waits, captures; **each step declares its
   expected state** (screen/mode after the step). A plan without
   expected states is not dispatchable.
2. **Oracle judging rules** — how the foundation decides pass/fail
   for this consumer: expected screen classification, motion
   requirement, mode-marker pattern (or waiver reason), state
   assertions, screenshot inspection points.
3. **Metric definitions** — what to sample and the thresholds that
   judge it (heap/frame floors by default; consumer metrics such
   as in-game progress, save-state deltas, AUTO-mode activity
   when a read route exists), each with pass criteria stated
   before the run.

**Same plan, sim first, then HIL:** the consumer's action plan
runs in simulation first (mode-reached evidence: asserted state +
screenshot; no sim pass, no board task), then the identical plan
— plus firmware-only steps the sim cannot validate, e.g.
dismissing the core instruction page — runs on the board under
the foundation's judging. Sim evidence never counts as board
pass; it only earns dispatch.

**Game eval as consumer:** a game supplies its action plan
(entry path, PLAY/AUTO, gameplay taps with coordinates and
expected screen per step), its oracle (in-game screen + motion +
mode marker/waiver), and its metrics (heap/frame plus game
state when readable). Everything else — queue, batching,
judging machinery, classification, ledger, hash-bound evidence —
is foundation. A new game, or a changed game version (bound by
package hash), re-runs sim pre-run before board dispatch;
unchanged hash reuses prior sim evidence.

The steps below are the foundation's per-release suite; consumer
evals plug into steps 7–8 (headline feature / soak) through this
interface rather than inventing their own pipeline.

## Steps

### 1. Host tests + render byte-identity / interior-hole check — Dev
- Purpose: catch logic/render regressions before board time.
- Evidence: host test log with pass count; render byte-identity hash
  vs previous release (or explained diff); interior-hole count across
  sampled poses including extreme actions.
- Pass: all host tests pass; byte-identity holds or diff
  explained+approved; interior holes = 0.
- Fail class: firmware.

### 2. QEMU smoke — Test
- Purpose: boot-path smoke without board.
- Evidence: QEMU run log, 4/4 fixtures.
- Pass: 4/4. Fail class: firmware.
- Honest limit: QEMU does not simulate Wi-Fi/screen/audio/SD. CI is
  not wired yet (workflow prepared; Lin choice pending) — run locally
  until then.

### 3. HIL boot/heap/frame/ops/Store tabs — Test
- Purpose: real board boot, memory, frame rate, page ops, Store.
- Evidence: HIL result ok=true (full profile); heap steady ≥16K/8K;
  frame p95 ≤60ms; Store Avatars+Backgrounds tabs render/switch,
  catalog loads, no crash/reboot.
- Pass: all checker checks pass.
- Fail class: perf-heap / firmware / checker.

### 4. OTA upgrade from previous published beta — Test
- Purpose: prove the upgrade path users actually take; no silent
  rollback (explicit outcome required).
- Evidence: HIL result ok=true (ota profile); check finds target,
  download, install, reboot, validated, "update succeeded", no
  rollback/crash/safe mode; steady floors hold; transient reported.
- Pass: all ota checks pass; version after reboot = target.
- Fail class: firmware / checker.
- Honest limit: a starting bench package relabeled from the new tree
  proves channel/flow, not the code diff. Second-reboot sticks check
  needs a follow-up no-flash task or explicit waiver — record which.

### 5. Safe-mode auto-recovery — Test
- Purpose: incomplete boots must self-recover, never loop, never
  require routine USB.
- Evidence: HIL result ok=true (safe-force / safe-recovery / safe
  episode); safe page appears, ~30s untouched auto-recovery exactly
  once, explicit outcome (updated or unavailable), return to normal,
  audio ok, second reboot still normal, heap floors hold.
- Pass: all safe checks pass. Fail class: firmware / checker.

### 6. Store install matrix — Test (NOT BUILT YET)
- Purpose: install paths are where SD/catalog/gating bugs live.
- Matrix: avatars / backgrounds / apps × install / select / update /
  delete / replace / full-SD / offline / downgrade.
- Evidence: per-cell result. Pass: every cell, or explicit Lin
  waiver per cell. Fail class: firmware / checker.
- Honest status: approved by Lin 2026-12-31 as coverage; checker and
  task generation are **not built**. Dev must provide hil ops or
  catalog fixtures to drive each cell, full-SD and offline fixtures,
  and downgrade-refusal evidence (incl. version-limited avatar
  gating: catalog-v2, capability flag, min_firmware, in-file TLV).

### 7. Headline feature board test — Dev defines, Test runs
- Purpose: the version's reason to exist works on the board, not
  just on host (e.g. beta.43 layered rendering: screenshots + heap/
  frame + bad-file fallback; beta.44 muse trigger: command
  round-trip from app to Muse and back).
- Evidence: board HIL result + inspected screenshots; floors hold.
- Pass: feature works on board. Fail class: firmware / perf-heap.

### 8. 1h soak — Test (PARTIAL)
- Purpose: leaks, heap trend, Wi-Fi/ws stability, thermal drift.
- Evidence: 1h capture, no crash/reboot loop, heap ≥16K/8K at end
  with no leak trend, frame p95 ≤60ms, ws stays up. App soak must
  declare `expect_screen=in_app` + `expect_motion=true` +
  `expect_log_regex` or `log_marker_waiver`, entry sequence with
  a screenshot after each tap, mid-run + final post-entry
  screenshots (three-evidence rule above); a soak on the
  instruction or static title page is a checker/authoring
  failure, void, never a pass.
- Pass: all of the above. Fail class: perf-heap / firmware.
- Honest limit: current checker capture cap is 900s/task; 1h needs
  chained phases or a checker extension before this step is fully
  automated.

### 9. Uncovered list for Lin hands-on — Lin
- Automation cannot cover: touch feel / tap targets, panel color /
  brightness, weak Wi-Fi, battery power, fresh-user onboarding first
  run, character look on device.
- Evidence: Lin's verdict. Pass: Lin accepts, or defects filed as
  new queue items. Fail class: blocked-on-Lin.
- Never claim these are covered by simulation or HIL.

## Report

One summary per release: per-step pass/fail/waived with evidence
links (HIL result ids, hashes), uncovered list, and the publish ask.
Numbers/paths/facts stay in; no compression.
