# Simulation System

Status: **Approved by Lin 2027-01-01.** Dev-only documentation: this file is guidance for a
developer's Muse. It is not compiled into firmware, not embedded
in any `.bin`, not shipped to the gadget, and adds no runtime
code, strings, or partition content.

Related: [fullstack-sim.md](fullstack-sim.md) (the Tier 1
implementation record this design generalises),
[firmware-eval-harness.md](firmware-eval-harness.md) (where sim
sits in the eval pipeline), [test-suite.md](test-suite.md),
[game-dev-harness.md](game-dev-harness.md),
[workflow.md](workflow.md) (dev/test split).

## Purpose

One simulation system whose job is to catch bad test scripts and
bad entry sequences in seconds on the host, before a real board
is spent on them. The incident that created it: board soaks sat
on an instruction/title screen while the checker reported
"running", and a Store plan that forgot `hil.page=2` tapped the
face tile and installed nothing (2026-12-31). Both were script
errors a faithful sim rejects immediately.

The sim is a **dispatch gate, never a board verdict**. A sim
pass earns the right to queue the identical sequence on real
hardware; heap, frame time, Wi-Fi, touch, audio, and SD
behaviour remain board-judged against unchanged floors.

## Scope boundary

This doc owns the simulation system: what runs, what is shimmed,
what counts as evidence, and how the sim itself is versioned.
Runtime contracts stay in their system design docs
([lua-apps.md](lua-apps.md), [ota-update.md](ota-update.md),
[character-engine.md](character-engine.md)); the sim references
them to check behaviour and never redefines them. If sim
behaviour and a system design doc disagree, the design doc wins
and the sim (or its shim) is the bug.

## Architecture

The core rule: **production code runs, leaf services are
shimmed, behaviour is never re-modelled.** If a behaviour
matters, the production C (or the production Lua app, under the
production Lua VM and heap cap) executes. A Python or JS
re-implementation of shell, Store, or game logic is a second
system that drifts; it is not simulation, it is a mock, and it
does not satisfy this design.

```mermaid
flowchart LR
  PLAN[Action plan<br/>hil.* console text] --> PARSE[Production parser<br/>muse_input_console_command]
  PARSE --> SHELL[Production shell<br/>muse_ui / muse_apps]
  SHELL --> STORE[Production Store<br/>muse_store]
  SHELL --> LUA[Production Lua app<br/>vendored Lua 5.4, same heap cap]
  SHELL --> AVA[Production avatar engine<br/>real render path]
  subgraph SHIMS[Leaf shims only]
    RT[FreeRTOS on pthreads]
    NVS[File-backed NVS]
    SD[Sandbox SD root]
    HTTP[Fixture HTTP<br/>local tree, no sockets]
    CLK[Virtual clock]
    IDLE[Audio / BLE / Link / OTA<br/>healthy-idle stubs]
  end
  SHELL -.-> SHIMS
  STORE -.-> HTTP
  LUA -.-> SD
  SHELL --> EVID[Evidence per step<br/>trace JSON + screenshot]
  EVID --> ORACLE{Oracle assertions<br/>state, not pixels alone}
  ORACLE -->|pass| DISPATCH[Earns HIL dispatch<br/>identical plan]
  ORACLE -->|fail| REJECT[Plan rejected on host<br/>board never spent]
```

### Real code vs shims

| Layer | Real (production, unchanged) | Shimmed (leaf only) |
|---|---|---|
| Input | `hil.*` plan parser, tap routing, page model | Console transport (stdin/file instead of serial) |
| Shell | `muse_ui`, `muse_apps`, pager, consent page | Display flush to framebuffer file |
| Store | `muse_store` catalog parse, hash/size gates, install/update/delete | HTTP fixture tree mirroring repo layout; offline flag |
| Apps | Lua 5.4 VM, host_api, app `main.lua`, heap cap | SD root directory, kv file backing |
| Avatar | Character engine, layered/flattened render | Framebuffer sink instead of panel |
| Platform | — | FreeRTOS tasks on pthreads, file-backed NVS, virtual clock, healthy-idle audio/BLE/Link/OTA/radio |

Every shim is listed, with its known divergence, in the Limits
section of the implementation record
([fullstack-sim.md](fullstack-sim.md)). A new shim, or a shim
that starts making decisions (branching on test intent,
returning success the device would not), is a design change:
it goes in this doc first, with the divergence stated. Stubs
report healthy idle state so production mutual-exclusion
branches run for real; a stub must never report a success the
real service could refuse (install committed, OTA applied,
pairing completed) — those outcomes are produced by production
code or not at all.

## Deterministic inputs and outputs

A sim run is a pure function of its declared inputs. Same
inputs, same trace, byte for byte.

**Inputs (all declared, all hashed into the evidence header):**

- Exact firmware source tree / package identity (version +
  SHA256 of the bench package the plan will later run against).
- The action plan text, verbatim.
- Fixture tree (catalog, manifests, app files) — generated at
  run time with correct sizes and SHA-256, never committed
  stale; the generator seed/inputs are recorded.
- Initial state: NVS image, SD root contents, installed-app
  set, selected character/background.
- Virtual start time and timezone; network mode
  (online-fixture / offline).
- Sim version (see Independent versioning).

**Determinism rules:**

- Virtual time advances only for a running op (bounded budget),
  an explicit `advance=MS`, `wait_idle`, or the per-step settle.
  Timing oracles (e.g. the 4 s delete-arm window, both sides)
  measure plan time, never host speed.
- No wall clock, no host randomness, no network, no locale or
  filesystem-order dependence in any oracle path. Anything the
  production code reads from a clock or RNG on device is fed
  from the virtual clock / a seeded source in sim, and the seed
  is an input.
- Host performance numbers are meaningless and must not be
  quoted as heap/frame evidence.

**Outputs (the evidence bundle, below):** per-step trace line,
per-step screenshot, final state dump, oracle verdicts. Two
runs with identical input hashes must produce identical traces
and screenshots; a diff is a sim defect (nondeterminism) and
blocks dispatch until classified — it is never waved through as
flakiness.

## Sim–HIL same-sequence consistency

One plan, two executors, one meaning.

- A plan is HIL console text (`hil.page=2`, `hil.open=store`,
  `hil.tap=226,128`, …) executed in sim through the production
  parser — the serial task's own entry point — so parsing,
  routing, and page semantics cannot diverge between sim and
  board.
- Sim-only ops are a closed, named set (`advance=MS`,
  `wait_idle`, `state`). They observe or move virtual time;
  they never change device-visible state. A plan containing any
  other sim-only verb is invalid for HIL and rejected.
- Steps the sim cannot validate (firmware-only surfaces, e.g.
  a core instruction/tap-to-start page outside the sim's
  registry) are declared in the plan header as board-prepended
  steps, with the reason. Undeclared board-only steps are how
  sequences silently fork; the declaration is what keeps "same
  sequence" honest.
- The board run executes the identical plan text (plus declared
  prepends). If the board run needs a tap the sim plan did not
  have, the plan is wrong: fix the plan, re-run sim, then
  re-dispatch with a new task id. Editing the sequence only on
  the board side voids the sim evidence.
- Changed package hash = fresh sim run. Unchanged hash may
  reuse prior sim evidence, cited by bundle id.

```mermaid
flowchart TD
  P[Plan authored<br/>hil.* text + declared board prepends] --> S[Sim run<br/>deterministic inputs]
  S --> O{Oracles pass<br/>every step?}
  O -->|no| CLS[Classify: bad plan /<br/>firmware bug / sim-shim bug]
  CLS --> FIX[Fix the classified layer<br/>floors never move]
  FIX --> P
  O -->|yes| B[Evidence bundle<br/>bound to version + hashes]
  B --> Q[Queue HIL<br/>identical plan text]
  Q --> H{Board run<br/>three-evidence proof}
  H -->|pass| DONE[Sequence proven<br/>sim + board agree]
  H -->|fail| DIV[Divergence is a defect:<br/>shim gap or board-only surface]
  DIV --> LEDGER[Defect ledger entry<br/>+ bench negative plan]
  LEDGER --> P
```

## Bad-script interception

The sim's first job is rejecting bad scripts cheaply. A plan is
rejected on the host — board never spent — when any oracle
fails. The interception classes, each with a bench negative
plan that must keep failing:

1. **Wrong screen / not entered.** Open is not visible:
   `hil.open=store` without `hil.page=2` leaves the app open but
   not visible; taps land elsewhere. Oracle asserts `page`,
   `app_visible`, and the mode the plan claims to reach (e.g.
   `screen=world`, `auto=true`), never just "app opened".
2. **Dead taps.** A tap that changes no state and no pixels
   where the plan expects progress (wrong coordinates, occluded
   or absent button, instruction page still up) fails the step
   oracle instead of passing silently into a soak.
3. **Soak without motion.** Long runs assert state/pixel motion
   between mid-run screenshots; a static screen during a claimed
   AUTO/play soak is a failure, not a pass.
4. **Consent and permission skips.** Opening an app whose
   consent fingerprint is ungranted must stop at the consent
   page; a plan that taps through coordinates assuming the game
   is up fails. Pre-grant is an explicit plan step, recorded.
5. **Lifecycle lies.** Install/update/delete/reinstall oracles
   check committed state (installed set, version, `kv.txt`
   preserved on update, fresh on reinstall, delete arm window
   both sides), not log lines alone.
6. **Offline and refusal paths.** With the offline fixture, the
   Store must refuse explicitly; a plan expecting install
   success offline fails in sim.
7. **Version/capability mismatch.** A plan or fixture declaring
   `min_firmware` / required capabilities above the target
   build fails before dispatch, as does a Lua app that exceeds
   the target heap cap on open.

Interception is only real if the negative plans stay negative:
each class keeps a bench plan in the acceptance set that must
be rejected. A sim change that makes a bench negative pass is a
regression, however green the positive plans look.

## Store flow

The Store is production code in sim; only transport is fixture
files. The flow under test is the device flow:

```mermaid
flowchart TD
  OPEN[hil.page=2, hil.open=store<br/>assert app_visible] --> FETCH[Catalog fetch<br/>fixture tree or offline]
  FETCH -->|offline| REFUSE[Explicit offline refusal<br/>Retry state asserted]
  FETCH -->|ok| LIST[Catalog list rendered<br/>entries gated by min_firmware<br/>and capabilities]
  LIST --> TAP[Tap install<br/>assert tap lands on entry]
  TAP --> GATE{Size + SHA256 +<br/>in-file declaration match?}
  GATE -->|no| REJECT2[Install refused<br/>nothing committed]
  GATE -->|yes| COMMIT[Atomic commit to SD root<br/>installed set + version asserted]
  COMMIT --> OPENAPP[Open app<br/>consent page if ungranted]
  OPENAPP --> UPDATE[Update: replaced=1<br/>kv.txt preserved]
  UPDATE --> DELETE[Delete: two taps<br/>inside arm window]
  DELETE --> GONE[Removed: existed=1 gone=1<br/>expired arm deletes nothing]
  GONE --> REINSTALL[Reinstall<br/>fresh kv asserted]
```

Rules: catalog/manifest fixtures are generated with correct
sizes and hashes at run time; a deliberately corrupted fixture
(wrong hash, wrong in-file version declaration, entry above
`min_firmware`) is a bench negative and must be refused with
nothing committed. Avatar/background entries follow the same
gates (catalog declaration must match the in-file declaration
exactly). Sim proves Store semantics and plan correctness; it
does not prove TLS, redirects, real network failure modes, or
SD-card timing — those stay board items in the fixed suite.

## Evidence: version-bound trace and screenshots

Every sim run emits one evidence bundle. Evidence that is not
bound to exact inputs is an anecdote.

**Bundle header (required, machine-readable):**

- Sim version; firmware version + bench package SHA256 the
  plan targets; source-tree identifier.
- Plan text hash; fixture generator inputs; initial-state
  description; virtual start time; network mode.
- Oracle set version; verdict summary (pass/fail counts).

**Per step:** the op verbatim, one JSON state line (`page`,
`on_face`, `app_open`, `app_visible`, `store_busy`,
`store_generation`, installed apps with version + kv, mode
fields the plan asserts), and a screenshot (`stepNN.ppm` or
PNG). Screenshots are inspected, not just stored: entry
screens, mode screens, and any step whose oracle is visual get
looked at, enlarged where text or small art matters.

**Binding rules:**

- A bundle is valid only for the exact package hash in its
  header. New package, new run, new bundle; citing a bundle
  across hashes is invalid evidence.
- Board reports cite the sim bundle id they dispatched from;
  divergence between sim trace and board screenshots is a
  classified defect (shim gap / board-only surface / firmware
  bug), entered in the defect ledger with a bench negative.
- Bundles are dev artifacts: stored with the task evidence,
  never shipped to the gadget, never containing tokens or
  personal data. Fixtures use generic names only.

## Acceptance criteria

The simulation system is accepted — and stays accepted — when
all three hold. Any one failing blocks sim-gated dispatch
until fixed; floors and oracles are never weakened to restore
green.

1. **Same-sequence parity.** For every dispatched sequence, the
   board executes the identical plan text the sim passed (plus
   declared board prepends), through the same production
   parser, against the package hash bound in the evidence
   bundle. A sequence edited only on the board side, or a
   bundle cited across hashes, fails acceptance on the spot.
2. **Bad scripts are intercepted on the host.** Every
   interception class above has a bench negative plan that the
   current sim rejects, and the correct version of each plan
   passes. The acceptance set (currently 29 oracles / 6
   scenarios in the Tier 1 record) is green, negatives
   included; a negative turning positive is a regression even
   if all positives pass.
3. **Deterministic, bound evidence.** Re-running any accepted
   plan with identical declared inputs reproduces the identical
   trace and screenshots, and every bundle carries the full
   header (sim version, firmware version + package SHA256,
   plan hash, fixture inputs, oracle verdicts). Nondeterminism
   or an unbound bundle fails acceptance; host numbers are
   never quoted as board heap/frame evidence.

## Independent versioning

The sim is versioned independently of firmware:
`sim-MAJOR.MINOR.PATCH`, recorded in every evidence header and
in the implementation record.

- **MAJOR** — plan language, oracle semantics, or evidence
  format changes incompatibly (old bundles/plans no longer
  comparable).
- **MINOR** — new production surface compiled in, new shim, new
  interception class or bench negative, new sim-only op.
- **PATCH** — shim fidelity fixes, fixture fixes, determinism
  fixes that change no semantics.

Rules: a sim release states which firmware versions it can
simulate (the compatibility line: production seams it depends
on, e.g. `MUSE_SD_ROOT`, console-command entry, page cache);
simulating a firmware tree outside that line is unsupported,
not best-effort. Firmware version bumps do not bump the sim,
and sim bumps never imply firmware behaviour changed. When a
firmware change breaks a production seam, the sim version that
restores it is a MINOR (or MAJOR if plan/oracle semantics
move), and previously issued bundles keep the sim version they
were produced with — evidence is never retroactively
relabelled.

## Limits (honest scope)

- Sim proves plan correctness, shell/Store/app semantics, and
  entry/mode reachability. It does not prove heap, frame time,
  Wi-Fi/pairing, touch hardware, audio, SD timing/removal, TLS,
  or OTA. Those are board items; sim green never substitutes.
- Registry and stub divergences are enumerated in
  [fullstack-sim.md](fullstack-sim.md) Limits and must stay
  enumerated there as they change. An unlisted divergence found
  on the board is a defect-ledger entry, not a shrug.
- App-internal sims (e.g. a game's own title-screen simulator)
  are consumers of this system, not replacements: they validate
  app-internal steps only, declare the firmware steps they
  cannot validate as board prepends, and meet the same
  evidence-binding rules.
