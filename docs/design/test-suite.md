# Muse Gadget — Fixed Per-Release Regression Suite

Version 2026-12-31.1. Approved by Lin 2026-12-31: every major beta runs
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
- Host/simulation evidence never counts as board pass. Rendering
  previews/judging use real firmware rendering; layered preview is
  supplementary only.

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
  with no leak trend, frame p95 ≤60ms, ws stays up.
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
