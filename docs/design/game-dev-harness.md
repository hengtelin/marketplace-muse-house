# Game Dev Harness

Status: **Approved by Lin 2027-01-01.** Dev-only documentation: guidance for a developer's
Muse making or reviewing a gadget game/app. Not compiled into
firmware, not embedded in any `.bin`, not shipped to the
gadget; games ship as Lua source on SD via the Store or a
user's own Muse push, never as harness code.

Related: [lua-apps.md](lua-apps.md) (sandbox + host_api),
[apps.md](apps.md), [fullstack-sim.md](fullstack-sim.md),
[firmware-eval-harness.md](firmware-eval-harness.md),
author guide `apps/README.md` (what authors follow; this doc
is why the loop is shaped this way).

## Purpose

A user's Muse writes a game, proves it reaches real gameplay
in simulation, then proves it on the board — without a soak
that sat on a title screen being called a pass.

## Scope boundary: system design vs this harness

This harness owns the game development/evaluation process:
entry plans, oracles, sim-then-board evidence, the two judges,
and the owner playtest gate. It does **not** define runtime
contracts. The Lua sandbox, heap and budget caps, host_api,
consent page, fixed trigger commands, typed state reporting,
and avatar actions are firmware system design, defined in
[lua-apps.md](lua-apps.md) and [apps.md](apps.md) — each with
its `min_firmware` and published/bench status there. A harness
doc must never present a bench-only interface as a current
contract: where this doc mentions such an interface, it names
the system design doc and the status to check, and the game
either capability-guards it, declares the `min_firmware` that
provides it, or does not use it. If this doc and a system
design doc disagree about runtime behaviour, the system
design doc wins and this doc is the bug. (Example: the Lua
heap cap is a runtime contract in lua-apps.md, not a harness
parameter — the harness only checks the game runs within
whatever cap its target firmware declares.)

## Diagrams

Dev-only: these diagrams are documentation, not shipped to the gadget.

### Architecture

Two different LLM judges review a game; they are never merged
into one score. The **simulated player judge** plays through
personas and reports the play trace, fun, and friction. The
**expert reviewer judge** scores against a rubric with genre
modules, using anchored blind pairwise comparison. Both only
filter and rank; the owner's playtest is the gate.

```mermaid
flowchart LR
  AUTHOR[Author Muse<br/>game + entry plan + oracle] --> PKG[Single package<br/>size + SHA256 pinned]
  PKG --> SIM[Simulation pre-run<br/>same plan, asserted state,<br/>screenshots]
  SIM --> BOARD[Board HIL via firmware harness<br/>entry, motion, mode marker,<br/>heap / frame floors]
  BOARD --> SIMJ[Simulated player judge<br/>personas, play trace,<br/>fun / friction]
  BOARD --> EXPJ[Expert reviewer judge<br/>rubric, genre modules,<br/>anchored blind pairwise]
  SIMJ --> FILTER[Filter / rank only<br/>separate findings, no merged score]
  EXPJ --> FILTER
  FILTER --> OWNER{Owner playtest<br/>the gate}
  BOARD --> OWNER
  OWNER -->|accept| SHIP[Store handoff<br/>Dev uploads, Test board-verifies]
  OWNER -->|no| AUTHOR
```

### Flow

```mermaid
flowchart TD
  S[Name target firmware +<br/>lua-apps.md contract status] --> B[Build game + entry plan + oracle]
  B --> SIM{Sim pre-run reaches<br/>asserted gameplay?}
  SIM -->|no| B
  SIM -->|yes| BOARD[Board HIL: consent, entry taps,<br/>screenshot each tap]
  BOARD --> EV{Three evidences:<br/>entry, motion, mode marker}
  EV -->|missing| VOID[Void run, never a pass]
  VOID --> B
  EV -->|present| PERF{Heap / frame floors<br/>with game running}
  PERF -->|fail| B
  PERF -->|pass| SIMJ[Simulated player judge<br/>personas play, trace,<br/>fun / friction report]
  PERF -->|pass| EXPJ[Expert reviewer judge<br/>rubric + genre modules,<br/>anchored blind pairwise]
  SIMJ --> FILTER[Separate findings<br/>filter / rank only]
  EXPJ --> FILTER
  FILTER --> OWNER{Owner playtest:<br/>hand-feel and fun}
  OWNER -->|accept| SHIP[Ship on owner go]
  OWNER -->|no| B
```

### LLM-as-judge calibration

Calibration here means measuring each judge separately
against the owner's labels and fixing rubric, prompt,
examples, and thresholds — not training model weights. The
simulated player judge (personas, play trace, fun/friction)
and the expert reviewer judge (rubric, genre modules,
anchored blind pairwise) are calibrated and reported
separately, never as one merged score. Judge scores only
filter and rank builds; agreement is reported per judge with
its sample size and date, never as a bare percentage.

Proposed calibration bar (draft — owner approval required
before enforcement; eval-framework changes need owner
agreement), applied to each judge separately: at least n=30
owner-labelled builds, at least 80% agreement with the
owner's playtest accept/reject verdict, and zero owner-caught
defect classes that judge missed in the labelled set. Below
n=15 agreement is a raw count only, with no "holds" claim;
n=15–29 is provisional. Owner labels are stored as one JSON
object per line in `docs/design/eval-labels/game.jsonl`
(fields: date, game id + version, judge, judge verdict,
owner verdict, defects named, who caught each defect first),
appended by Dev from the playtest record; no personal data.

```mermaid
flowchart TD
  BUILD[Game build + sim / board<br/>screenshots and state] --> SIMJ[Simulated player judge<br/>personas, play trace,<br/>fun / friction]
  BUILD --> EXPJ[Expert reviewer judge<br/>rubric, genre modules,<br/>anchored blind pairwise]
  SIMJ --> OUT[Separate scores + defect lists<br/>filter / rank only]
  EXPJ --> OUT
  OUT --> OWNER[Owner labels<br/>playtest accept / reject / defects]
  OWNER --> AGREE[Agreement measured<br/>judge vs owner, with n and date]
  AGREE --> Q{Agreement holds<br/>and no missed defect class?}
  Q -->|no| CAL[Calibrate separately:<br/>player personas / trace prompts;<br/>expert rubric / genre anchors]
  CAL --> BENCH[Bench set: golden frames,<br/>wrong-screen and locked-item negatives]
  BENCH --> REEVAL[Re-eval both judges on bench<br/>agreement per judge]
  REEVAL --> AGREE
  Q -->|yes| KEEP[Keep judges as filter only<br/>owner playtest remains the gate]
```

### Judge-to-generation improvement loop

The defect ledger is [defect-ledger.md](defect-ledger.md) in
this directory, shared by all three harnesses: Dev owns the
file (public repo, English), game work supplies entries
through its eval/playtest record, and Dev appends them in the
same change that fixes or classifies the defect. One row per
defect: date, domain, defect class, example (game id +
version), who caught it first (simulated player judge /
expert reviewer judge / oracle / owner / board), gap type
(generation / detection / judging), and the resulting bench
negative, oracle/detector rule, or author-guide change. A
loop step with no ledger row, bench negative, or named check
has not happened.

```mermaid
flowchart TD
  SIMJ[Simulated player judge<br/>personas, play trace,<br/>fun / friction] --> FIND[Separate judge findings +<br/>owner-caught defects]
  EXPJ[Expert reviewer judge<br/>rubric, genre modules,<br/>anchored blind pairwise] --> FIND
  FIND --> LEDGER[Defect ledger<br/>class, example, who caught it first,<br/>which judge saw / missed it]
  LEDGER --> CLASS{Classify the gap}
  CLASS -->|generation| SKILL[Update author skill / guide<br/>templates, design-lock checklist]
  CLASS -->|detection| NEG[Add bench negative<br/>e.g. title-screen soak]
  NEG --> DET[New oracle / detector rule<br/>entry, motion, mode marker]
  CLASS -->|judging| CAL[Recalibrate the judge that missed it<br/>player personas or expert rubric / anchors]
  SKILL --> REGEN[Rebuild game + entry plan]
  DET --> REGEN
  CAL --> REEVAL[Re-eval: sim pre-run, board HIL,<br/>simulated player judge and<br/>expert reviewer judge separately]
  REGEN --> REEVAL
  REEVAL --> OWNER{Owner playtest verdict}
  OWNER -->|new defect caught| LEDGER
  OWNER -->|accept| SHIP[Ship on owner go<br/>labels feed calibration]
```

## Requirements

Runtime contracts referenced below are defined in
[lua-apps.md](lua-apps.md) / [apps.md](apps.md) with
`min_firmware` and published/bench status; this section states
only what the development/evaluation process must do with
them. As of the 2026-12-31 draft, the published line is
v1.6.1 (stable) and v1.6.2-beta.43 (prerelease); the consent
page, fixed trigger commands, typed state reporting, and
eat/drink/give avatar actions exist only in bench candidates
(beta.44–beta.48 line, merged candidate pending) and are
**not** current contracts — check lua-apps.md status before
designing around any of them.

- R1. **State the target contract up front.** Before designing,
  name the target firmware and read its sandbox/host_api
  contract in lua-apps.md (caps, budgets, what routes do not
  exist). Material limitations are stated to the owner in the
  same pass as any platform choice, never discovered later.
  Using an interface whose status is bench-only requires
  either a capability guard with a working fallback on
  published firmware, or an explicit `min_firmware`
  declaration the owner accepts — state which.
- R2. **Consent/instructions split is checked, not defined,
  here.** Where core consent ends and in-app instructions
  begin is system design (lua-apps.md, apps.md, author guide
  templates). The harness checks the shipped behaviour matches
  the target firmware's contract: first-run and
  permission-change flows exercised on the board, instructions
  reachable and re-viewable in-app, Exit always core-owned.
- R3. **Small-screen usability is evidence, not assertion.**
  Tap-target sizes, label placement, and scene style follow
  the author guide; the harness requires rendered frames at
  real size plus board tap evidence (entry plan taps land on
  the intended controls), not a claim that targets are big
  enough.
- R4. **Capability-guard everything newer than the target.**
  Any action/prop/feature beyond the target firmware's
  published contract is queried at runtime with a tested
  fallback (the fallback path is exercised in sim or on the
  board, not just written). Declaring a feature old firmware
  rejects means the app waits for that firmware or ships a
  dual manifest — state which, per lua-apps.md.
- R5. **Muse-interaction flows are evaluated against their
  status.** Fixed trigger commands, typed state reporting,
  and device-initiated daily-plan flows are system design in
  lua-apps.md (bench-only as of this draft). When a game uses
  them under R1's guard/`min_firmware` rule, evaluation must
  cover: offline/timeout fallback (game never blocks waiting
  for Muse), no plan or earnings while the device is off,
  and events never presented as user speech. None of this
  makes the interface a current contract.
- R6. **Sim first, same plan, then board.** The entry/gameplay
  tap plan runs in simulation first with asserted state +
  screenshots (target mode actually reached); no sim pass, no
  board task. The board run prepends firmware-only steps the
  sim cannot validate (consent page where the target firmware
  has one, tap-to-start). Sim PASS earns dispatch only.
- R7. **Frozen design list.** Each game keeps a fixed design
  list (e.g. Market Farm `DESIGN_LOCK.md`); a locked-item
  violation is a FAIL, compromises are reported, never silently
  substituted. Real code-rendered frames only — AI key art is
  never presented as a render.
- R8. **One package, one upload.** App delivery is a single
  package with size/SHA256; install/replace/bad-hash behaviour
  is checked against the Store contract in lua-apps.md/apps.md.
  Many apps must never block OTA.
- R9. **Handoff after owner go.** Owner playtest acceptance is
  not publication. Sequence: game work delivers the package
  (id, version, size/SHA256, declared `min_firmware`/features,
  sim + board evidence, judge findings) → Dev, as sole writer
  of the public repo, uploads the package and Store catalog
  entry and verifies the live catalog hashes match → Test
  board-verifies from the catalog (install / update / delete /
  reinstall, entry evidence, heap/frame with the game running)
  → only then is the game called shipped; a catalog or board
  failure goes to the defect ledger and back to game work,
  never silently patched in the catalog.

## Invariants

- I1. **Open ≠ entered ≠ playing.** Board evidence needs the
  three evidences from the firmware harness: entry sequence
  with screenshot after each tap, motion after the last tap,
  mode marker or recorded waiver. A static title/menu soak is
  void, never a pass. Origin: two wrong-screen soaks,
  2026-12-31.
- I2. **Interface contracts are verified against system
  design, never restated here.** Typed state reporting and
  fixed trigger commands — schema, caps, whitelist, rate
  limits, offline behaviour — are defined in lua-apps.md with
  their status (bench-only as of this draft). The harness
  invariant is narrower: a game may only use them under R1/R5,
  and evaluation evidence must show malformed/oversize input
  refused, offline fallback taken, and app-triggered events
  never presented as user speech, on the firmware that
  actually provides the interface.
- I3. **Save data survives the lifecycle.** kv persists across
  update/replace; delete/reinstall starts fresh; preservation
  claims need read-back evidence or are labelled inferred.
- I4. **Performance is board-judged.** Heap/frame floors from
  the firmware harness apply with the game running; host frame
  numbers are never quoted as board numbers. Long soaks watch
  heap trend, not just endpoints.
- I5. **No-mouth characters stay no-mouth** in game actions,
  per [avatar-dev-harness.md](avatar-dev-harness.md) I4;
  action/prop behaviour itself is system design in
  lua-apps.md (eat/drink/give bench-only as of this draft),
  checked here only for the no-mouth invariant and the R4
  fallback on published firmware.
- I6. **Hand-feel is the owner's.** Tap feel, readability at
  arm's length, and fun are not automatable; screenshots plus
  the owner's verdict close the loop. Never claim a game is
  fun or board-verified from sim alone.

## Tests

- Manifest/package validation: schema, feature declarations,
  size/hash pinning, glyph/sprite caps (`apps/tools/`).
- Simulation pre-run: entry plan reaches asserted gameplay
  state (e.g. screen=world, auto=true) with screenshots;
  full-stack sim for Store/consent/lifecycle paths.
- Board HIL via the firmware harness consumer interface:
  action plan + oracle + metrics, three-evidence rule,
  heap/frame floors, replace/bad-hash cells, soak with motion.
- Store install matrix cells for apps (install / select /
  update / delete / replace / full / offline / downgrade):
  **GAP** until fixtures land (see test-suite step 6).
- Owner playtest: **HARDWARE-GATED** — hand-feel and fun.

## For the user's Muse

When asked to make a game: name the target firmware and its
lua-apps.md contract before designing around it, build the entry plan and oracle with
the game (not after), show real rendered frames, and report
sim vs board evidence separately. Never publish to the Store
catalog or push to a user's gadget without their explicit go.
