# Development workflow (dev / test split)

Status: Lin-approved 2026-12-30 (13 items approved one by one,
plus 3 decisions). This file is the contract between the
**Gadget Dev** chat (writes code, packages firmware) and the
**Gadget Test** chat (runs the HIL queue — 真板自动测试,
hardware-in-the-loop on a real board — and reports results).
They verify each other; neither publishes alone.

名词：HIL = 真板自动测试；gate（门禁）= 发布前必须过的
自检，不过不许发布；SHA256 = 文件指纹，确认拿到的包和
打包的是同一个。

## Design docs: one home

- `docs/design/` in this repo is the only formal design-doc
  home (Lin-approved 2026-12-30). The firmware tree's
  `esp32/docs/design/` files were migrated here
  (audio-play-url, provisioning-reuse-wifi,
  wifi-auth-expire-and-token-preserve added; avatar-pool
  merged; face-only repo copy was already the newer superset).
  Do not start a second design-doc home.
- Local clone: pull before editing docs; a clone more than
  one stable release behind gets re-cloned, never patched
  (origin: a stale v1.6.0 clone sat next to v1.6.1 + beta.31).

## Design-doc sync checklist (every functional change)

Report the checklist result with the delivery:

1. The matching `docs/design/` file updated?
2. `docs/design/versioning.md` status line current?
3. README status line current?
4. Site copy needs to follow? (Site deploys only on Lin's go.)
5. Unfinished / awaiting-decision items written into the
   design file's open-questions section — not left only in chat
   (origin: Lua app→Muse trigger spec lived only in chat).

## Dev log: daily

- One file per day, `docs/dev-log/YYYY-MM-DD.md`, index in
  `docs/dev-log/README.md`, newest first.
- Every working day gets an entry before the day ends, even
  three lines; a missed day is backfilled next day and marked
  补记 (backfilled). Dev and Test write into the same day
  file, each signing its own section.
- Template:

```markdown
# YYYY-MM-DD 开发日志

## 今天做了什么
- （一句话一件事，带版本号/文件路径）

## 验证到什么程度
- （跑了什么测试、结果数字；没验证的明说没验证）

## 还欠什么 / 卡在哪
- （欠的板测、等 Lin 决定的事、被权限挡住的事，写清卡谁）
```

## Dev → Test handoff: a package is complete or it goes back

Dev delivering a firmware package must include all six:

1. Version number (bench/HIL builds: `<version>-bench`).
2. Package file path(s).
3. SHA256 of each file.
4. Ready-to-paste flash command with the current COM port.
5. Gate evidence file path (`OOM-VALIDATION-v<version>.md`).
6. What changed / what did not change in this version.

Missing any one, Test may return it untested.

## Test → Dev report: evidence or it didn't happen

Every test report carries:

1. Task id.
2. Pass/fail numbers (e.g. 10/12).
3. One-sentence cause per failure.
4. Result link or log path.

"Tested it" with no evidence is not a report; Dev may demand
the evidence before continuing.

## Failure loop

- Fail → diagnose and fix → retest under a **new task id**;
  old results stay in the queue and the dev log. No re-running
  an unfixed build hoping it passes (HIL dedupes task ids;
  a reused id is rejected and the round is wasted).
- Pending tasks run one by one in queue order, develop → test
  → iterate until all pass; one board, one test at a time.

## Publish order (fixed, no skipping)

1. Dev packages + gate evidence.
2. Test HIL all-pass.
3. Lin says go.
4. Publish.
5. Post-publish check: Latest not displaced by a beta,
   release-notes status line set to published, that day's
   dev-log entry written.

Any step failing stops the sequence at that step, with the
blocker stated plainly. Publishing is always Lin's call.

## Blocked on Lin: ping immediately

Anything only Lin can unblock — insert SD card, grant a
permission, make a decision, touch the board — is pinged in
the owning chat as soon as it is found, as one concrete
action, never batched for later. Independent tasks keep
moving meanwhile; one blocker never stops the whole queue.
