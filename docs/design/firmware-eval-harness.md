# Firmware Eval Harness

Status: **Approved by Lin 2027-01-01.** Dev-only documentation: this file is guidance for a
developer's Muse. It is not compiled into firmware, not embedded
in any `.bin`, not shipped to the gadget, and adds no runtime
code, strings, or partition content.

Related: [test-suite.md](test-suite.md) (the fixed per-release
suite this harness operationalises),
[fullstack-sim.md](fullstack-sim.md),
[workflow.md](workflow.md) (dev/test split),
[ota-update.md](ota-update.md),
[versioning.md](versioning.md).

## Purpose

One repeatable way to answer "is this firmware build safe to
publish?" with evidence instead of opinion. The harness is the
system-level foundation: specific evals (avatar, game, headline
feature) plug into it as consumers and supply an action plan,
oracle rules, and metrics; they do not invent parallel pipelines.

## Scope boundary: system design vs this harness

Firmware **system design** and the development/evaluation
**harness** are two different things and are written separately:

- System design docs own runtime contracts — what the firmware
  does on the device: OTA and safe-mode behaviour
  ([ota-update.md](ota-update.md)), boot/memory rules
  ([boot-and-memory.md](boot-and-memory.md)), Lua sandbox and
  host_api including heap caps and trigger/state/consent
  interfaces ([lua-apps.md](lua-apps.md)), character format and
  layered rendering ([character-engine.md](character-engine.md),
  [multilayer-character.md](multilayer-character.md)), and
  version status ([versioning.md](versioning.md)). A runtime
  contract is defined there, with its `min_firmware` and
  published/bench status — never in a harness doc.
- This harness owns only the development/evaluation process:
  how a build is packaged, tested cheapest-first, judged
  against floors, classified on failure, and handed off for a
  publish decision. It references runtime contracts to check
  them; it does not restate or redefine them. If a harness doc
  and a system design doc disagree about runtime behaviour,
  the system design doc wins and the harness doc is the bug.
- The same split applies to the avatar and game harnesses:
  they own review process and evidence, not file formats,
  sandbox limits, or host interfaces.

## Diagrams

Dev-only: these diagrams are documentation, not shipped to the gadget.

### Architecture

```mermaid
flowchart LR
  DEV[Dev: code + package<br/>public repo] --> PKG[Package: path, size,<br/>SHA256, app_desc, markers]
  PKG --> HOST[Host tests +<br/>byte-identity]
  HOST --> QEMU[QEMU smoke<br/>old-data fixtures]
  QEMU --> SIM[Tier 1 full-stack sim]
  SIM --> HIL[Real-board HIL<br/>Test owns queue + private repo]
  HIL --> GATE{Fixed suite green<br/>or Lin waiver per step}
  GATE --> LIN{Lin publish call}
  CONSUMER[Consumer evals: avatar, game,<br/>headline feature] -. action plan + oracle + metrics .-> SIM
  CONSUMER -. same plan .-> HIL
```

### Flow

```mermaid
flowchart TD
  S[Identify exact package + hashes] --> L[Run layers cheapest first]
  L --> F{Layer passes?}
  F -->|no| CLS[Classify failure first]
  CLS --> FIX[Fix checker or firmware<br/>floors never move]
  FIX --> L
  F -->|yes, more layers| L
  F -->|all layers| SUITE[Fixed suite: OTA, safe-mode,<br/>Store matrix, feature, 1 h soak]
  SUITE --> U[Uncovered list for Lin]
  U --> P{Lin go?}
  P -->|yes| PUB[Publish, verify Latest]
  P -->|no| HOLD[Hold, status line updated]
```

### Reviewer calibration (no LLM judge in firmware)

Firmware evaluation has **no LLM judge**. Where an LLM reviews
results (failure classification, oracle or screen judgement),
it is an advisory reviewer only: coded gates and board
evidence decide, never a reviewer score. Calibration means
measuring that reviewer against recorded verdicts and fixing
rubric, prompt, examples, and thresholds — not training model
weights. Agreement is reported with sample size and date.

Proposed calibration bar (draft — owner approval required
before enforcement; eval-framework changes need owner
agreement): at least n=30 labelled runs, at least 90%
classification agreement with recorded board/owner verdicts,
and zero missed release-blocking failure classes. Below n=15
the agreement is reported as a raw count only, with no
"holds" claim; n=15–29 is provisional. Reviewer labels are
stored as one JSON object per line in
`docs/design/eval-labels/firmware.jsonl` (fields: date, build
version + SHA256, reviewer classification, recorded verdict,
failure class, who caught it first), appended by Dev from
Test reports; no personal data, no tokens.

```mermaid
flowchart TD
  RUN[Run evidence: logs, screenshots,<br/>heap / frame, exact build] --> JUDGE[LLM reviewer / classifier<br/>advisory only]
  JUDGE --> OUT[Classification + findings<br/>never a pass]
  OUT --> LABELS[Recorded labels<br/>board verdicts, owner publish / waiver]
  LABELS --> AGREE[Agreement measured<br/>reviewer vs verdicts, with n and date]
  AGREE --> Q{Agreement holds<br/>and no missed failure class?}
  Q -->|no| CAL[Calibrate: rubric, prompt,<br/>examples, thresholds]
  CAL --> BENCH[Bench set: old-data fixtures,<br/>known failure-class negatives]
  BENCH --> REEVAL[Re-eval reviewer on bench]
  REEVAL --> AGREE
  Q -->|yes| KEEP[Keep reviewer advisory<br/>coded gates + board remain the gate]
```

### Reviewer-to-generation improvement loop

The defect ledger is a real file, not just a diagram node:
[defect-ledger.md](defect-ledger.md) in this directory,
shared by the firmware, avatar, and game harnesses. Dev owns
the file (public repo, English); Test, character, and game
work supply entries through their reports and Dev appends
them in the same change that fixes or classifies the defect.
One row per defect class instance with fields: date, domain
(firmware/avatar/game), defect class, example (build/character/
game + version), who caught it first (coded gate / judge /
reviewer / owner / board), gap type (generation / detection /
judging), and the resulting bench negative, detector, or skill
change. A loop step that does not land a ledger row, a bench
negative, or a named check has not happened.

```mermaid
flowchart TD
  FIND[Reviewer findings +<br/>owner / board-caught defects] --> LEDGER[Defect ledger<br/>failure class, example, first catcher]
  LEDGER --> CLASS{Classify the gap}
  CLASS -->|generation| SKILL[Update dev skill / workflow<br/>checklist, package rules]
  CLASS -->|detection| NEG[Add bench negative<br/>fixture or failing case]
  NEG --> DET[New detector / gate rule<br/>floors and caps never move]
  CLASS -->|judging| CAL[Recalibrate reviewer<br/>rubric / prompt / examples]
  SKILL --> REGEN[New package, new version]
  DET --> REGEN
  CAL --> REEVAL[Re-eval: host, QEMU, sim,<br/>board HIL, fixed suite]
  REGEN --> REEVAL
  REEVAL --> OWNER{Owner publish call}
  OWNER -->|new defect caught| LEDGER
  OWNER -->|go| PUB[Publish, verify Latest<br/>labels feed calibration]
```

## Requirements

- R1. **Layered evidence, cheapest first.** Host tests and render
  byte-identity, then QEMU smoke, then the Tier 1 full-stack
  simulator, then real-board HIL (hardware-in-the-loop). A layer
  earns dispatch to the next; it never substitutes for it. Host
  or sim PASS is never a board PASS.
- R2. **Fixed suite per major beta.** Every major beta runs the
  whole suite in [test-suite.md](test-suite.md) in order: host +
  byte-identity, QEMU, HIL boot/heap/frame/Store, OTA from the
  previous published release, safe-mode recovery, Store install
  matrix, headline feature, 1 h soak, uncovered list for Lin.
  Suite green, or an explicit Lin waiver recorded per step,
  before anyone asks Lin to publish. No silent skips.
- R3. **Floors and caps never move to pass.** Steady internal
  heap ≥16K free, largest block ≥8K, frame p95 ≤60 ms. OTA
  check/download transients are judged explicitly (reported,
  must complete and recover), never silently ignored and never
  judged by steady floors. Fix the checker or the firmware;
  never lower the floor.
- R4. **Evidence is bound to the exact build.** Every result
  records package path, size, SHA256, exact `app_desc` version,
  bench/normal markers (`@hil>0` bench, `@hil=0` normal), and
  `mgst_=0` (tokenless). Evidence from one build never counts
  for another; a relabelled tree proves only what it is.
- R5. **One board, one test, queue order.** Dependents never
  advance past a failed or unverified step. Fresh HIL task id
  per retest; executed ids are never resent. Assets-first: the
  private HIL release is verified before the task is pushed.
- R6. **Dev/test split.** Dev writes code, packages firmware,
  and owns the public repo; Test owns the HIL queue, heartbeat,
  verdicts, and the private HIL repo. A package handoff carries
  version, paths, SHA256s, flash command with current COM port,
  gate evidence, and what changed / did not change. A test
  report carries task id, pass/fail numbers, one-line failure
  cause, and a result link. HIL PASS is not publish
  authorisation; publishing is Lin's call.
- R7. **Bench builds stay private.** Test-hook builds carry a
  `-bench` version suffix, go only to the private HIL repo,
  and are never published or put on an OTA channel. No build
  handed out ever contains a personal token.
- R8. **Consumer interface.** A consumer eval supplies: (1) an
  action plan — ordered taps/waits/captures, each step declaring
  its expected screen/mode; (2) oracle rules — screen
  classification, motion requirement, mode marker or recorded
  waiver, state assertions; (3) metric definitions with pass
  criteria stated before the run. A plan without expected
  states is not dispatchable. The same plan runs in sim first,
  then on the board with firmware-only steps prepended.

## Invariants

- I1. **Open is not entered; entered is not playing.** App
  entry/soak tasks need three evidences — entry sequence with a
  screenshot after each tap, motion after the last tap, and a
  mode marker or recorded waiver. Missing any one = void run,
  never a pass. Origin: two 2026-12-31 Market Farm soaks judged
  on the wrong screen while every op check passed.
- I2. **Classify before re-dispatch.** Every failure is classed
  first (compile timeout / task too long / environment /
  infra-race / checker / firmware / perf-heap / blocked-on-Lin).
  Never re-send the same long task unchanged; split, fix, or
  escalate. Origin: heartbeat re-dispatch loop, 2026-12-30.
- I3. **A checker that cannot fail on the real defect is
  decoration.** Incidents become named checks in the defect
  ledger; phase-scoping bugs in the checker are fixed in the
  checker, with floors unchanged. Origin: OTA rounds r2–r4
  scored FAIL on checker phase-scoping while the flow passed.
- I4. **OTA outcome evidence is explicit, never silent.**
  The runtime contract (explicit upgrade outcome, safe-mode
  auto-return, no routine USB forcing) lives in
  [ota-update.md](ota-update.md); this harness requires the
  run evidence to state the outcome (updated / already newest
  / failed / rolled back) and treats success-then-silent-old-
  version as a failed run, not a pass.
- I5. **Runtime invariants are checked, not redefined here.**
  Example: the no-flash/NVS-from-PSRAM-stack rule (reads crash
  too; origin beta.30–38 reboot loops) is defined in the
  system design docs ([boot-and-memory.md](boot-and-memory.md),
  [ota-update.md](ota-update.md)). The harness contribution is
  the check: a serial-log-named failure class, a bench
  negative, and a gate that can fail on it — see I3.
- I6. **Never assure boot/Wi-Fi/pairing/OTA from source.**
  Those claims need board evidence or are labelled unverified.
- I7. **Version truth.** One version number = one code tree;
  release notes carry a status line (`packaged, NOT published`
  / `published <date>` / `HIL failed <date>, do not publish`)
  updated when status changes; `app_desc` matches the package
  version exactly (a `-bench` string in a normal package is a
  packaging defect, caught before HIL).
- I8. **English only on GitHub**, public or private: code
  comments, docs, commit messages, release notes. Check for
  residue before pushing.

## Tests

- Host tests + render byte-identity / interior-hole census:
  per [test-suite.md](test-suite.md) step 1; byte-identity hash
  vs previous release or explained, approved diff.
- QEMU smoke: 4/4 old-data fixtures locally; CI wiring is
  **GAP** (workflow file prepared, route awaiting Lin).
  QEMU does not simulate Wi-Fi/screen/audio/SD.
- Full-stack sim acceptance: see
  [fullstack-sim.md](fullstack-sim.md) (29/29 oracles,
  2026-12-31). Sim PASS earns HIL dispatch only.
- HIL steps 3–8 of the fixed suite: **HARDWARE-GATED**, judged
  by the checker with the floors in R3 and the three-evidence
  rule in I1. Store install matrix and automated 1 h soak are
  **GAP** until hil ops/fixtures and chained phases land.
- Step 9 uncovered list (touch feel, panel, weak Wi-Fi,
  battery, onboarding, character look): Lin's verdict only;
  never claim sim/HIL covers it.

## For the user's Muse

When asked to evaluate a firmware build: identify the exact
package and hashes first, run layers cheapest-first, report
pass/fail numbers with the failure class and evidence paths,
and state plainly what is board-verified vs host-only vs
unverified. Do not publish, push, or flash a user's board
without their explicit go.
