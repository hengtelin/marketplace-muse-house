# Avatar Dev Harness

Status: **Approved by Lin 2027-01-01.** Dev-only documentation: guidance for a developer's
Muse making or reviewing a character. Not compiled into
firmware, not embedded in any `.bin`, not shipped to the
gadget; characters themselves ship as `.mchar` data, never as
harness code.

Related: [character-engine.md](character-engine.md),
[multilayer-character.md](multilayer-character.md),
[sd-characters.md](sd-characters.md),
[avatar-pool.md](avatar-pool.md),
[firmware-eval-harness.md](firmware-eval-harness.md).
Process skills (read first, this doc is the invariant summary):
`skill/character_creation/SKILL.md`, `skill/avatar_eval/SKILL.md`,
`skill/avatar_generation_system/SKILL.md`.

## Purpose

Make a character that still looks like itself while it moves on
a 320×240 gadget screen — and prove it with the real firmware
rendering, not a prettier preview. Scores filter and rank; the
owner's verdict is the gate.

## Scope boundary: system design vs this harness

This harness owns the character development/evaluation
process: references, variants, judges, junction evidence, and
the owner gate. It does not define runtime contracts — the
`.mchar` format, rig/layer semantics, catalog fields, and
`min_firmware`/capability gating are system design, defined in
[character-engine.md](character-engine.md),
[multilayer-character.md](multilayer-character.md),
[sd-characters.md](sd-characters.md), and
[avatar-pool.md](avatar-pool.md) with their published/bench
status. This doc references those contracts to check a
candidate against them; if the two disagree about runtime
behaviour, the system design doc wins and this doc is the bug.

## Diagrams

Dev-only: these diagrams are documentation, not shipped to the gadget.

Three separate reviews judge every candidate — a similarity
judge, an art / taste judge, and a completeness review. None
of them can pass a character: their scores only filter and
rank candidates, and every deviation they find is relayed to
the owner, never accepted on the owner's behalf by a reviewer.
The owner's verdict is the only gate.

### Architecture

```mermaid
flowchart LR
  REF[References<br/>device-close first] --> GEN[Generator<br/>flat-colour layers]
  GEN --> A[Variant A<br/>skeleton-full]
  GEN --> B[Variant B<br/>likeness-max]
  A --> ENG[Production engine<br/>real firmware render]
  B --> ENG
  ENG --> BOARD[Board check via firmware harness<br/>on-device look, frame / heap,<br/>layers evidence]
  ENG --> SIM[Similarity judge<br/>ranking + lower bound<br/>+ feature deviations]
  ENG --> ART[Art / taste judge<br/>independent, before selection]
  ENG --> COMP[Completeness review<br/>census, junctions, gaps,<br/>byte-identity, layers evidence]
  SIM --> FILTER[Scores filter / rank only<br/>never a pass]
  ART --> FILTER
  COMP --> FILTER
  SIM --> DEV[Deviation list<br/>relayed to owner,<br/>never reviewer-accepted]
  ART --> DEV
  COMP --> DEV
  FILTER --> OWNER{Owner verdict<br/>the only gate}
  DEV --> OWNER
  BOARD --> OWNER
  OWNER -->|accept| POOL[Pool / Store<br/>generic name, version-limited]
  OWNER -->|deviations / reject| GEN
```

### Flow

```mermaid
flowchart TD
  S[Search references] --> F[Four drafts, originals alongside]
  F --> V[Variants A and B, mouth choice]
  V --> R[Render via firmware path, GIF preview]
  R --> SIM[Similarity judge<br/>ranking + lower bound<br/>+ feature deviations]
  R --> ART[Art / taste judge<br/>independent, before selection]
  R --> C{Completeness review<br/>auto-detect}
  C -->|defect| FIX[Auto-fix, re-eval]
  FIX --> R
  C -->|clean| J{Regions + 5 junction close-ups<br/>rounds 2-5}
  J -->|fail| V
  J -->|converged| D[Deviation list relayed to owner<br/>never reviewer-accepted]
  SIM --> D
  ART --> D
  D --> FILTER[Scores filter / rank only<br/>no score is a pass]
  FILTER --> O{Owner acceptance<br/>the only gate}
  O -->|no| V
  O -->|yes| P[Pool after junction audit]
```

### LLM-as-judge calibration

Calibration here means measuring the judges against the
owner's labels and fixing rubric, prompt, examples, and
thresholds — not training model weights. Judge scores still
only filter and rank; agreement is reported with its sample
size and date, never as a bare percentage.

Proposed calibration bar (draft — owner approval required
before enforcement; eval-framework changes need owner
agreement), applied per judge: at least n=30 owner-labelled
candidates, at least 80% agreement with the owner's
accept/reject verdict, and zero owner-caught defect classes
the judge missed in the labelled set. Below n=15 agreement is
a raw count only, with no "holds" claim; n=15–29 is
provisional. Owner labels are stored as one JSON object per
line in `docs/design/eval-labels/avatar.jsonl` (fields: date,
character id + version, judge, judge verdict, owner verdict,
deviations named, who caught each defect first), appended by
Dev from the character review record; generic character names
only, no personal data.

```mermaid
flowchart TD
  CAND[Candidate + references<br/>real firmware render] --> JUDGES[Three judges: similarity,<br/>art / taste, completeness]
  JUDGES --> OUT[Scores + deviation list<br/>filter / rank only]
  OUT --> OWNER[Owner labels<br/>accept / reject / deviations]
  OWNER --> AGREE[Agreement measured<br/>judge vs owner, with n and date]
  AGREE --> Q{Agreement holds<br/>and no missed defect class?}
  Q -->|no| CAL[Calibrate: rubric, prompt,<br/>examples, thresholds]
  CAL --> BENCH[Bench set<br/>positives + bench negatives]
  BENCH --> REEVAL[Re-eval judges on bench]
  REEVAL --> AGREE
  Q -->|yes| KEEP[Keep judges as filter only<br/>owner remains the gate]
```

### Judge-to-generation improvement loop

The defect ledger is [defect-ledger.md](defect-ledger.md) in
this directory, shared by all three harnesses: Dev owns the
file (public repo, English), character work supplies entries
through its review record, and Dev appends them in the same
change that fixes or classifies the defect. One row per
defect: date, domain, defect class, example (character id +
version), who caught it first (judge / completeness review /
owner / board), gap type (generation / detection / judging),
and the resulting bench negative, detector/autofix rule, or
skill change. A loop step with no ledger row, bench negative,
or named check has not happened.

```mermaid
flowchart TD
  FIND[Judge findings +<br/>owner-caught defects] --> LEDGER[Defect ledger<br/>class, example, who caught it first]
  LEDGER --> CLASS{Classify the gap}
  CLASS -->|generation| SKILL[Update generation skill<br/>checklist, template, tracing rule]
  CLASS -->|detection| NEG[Add bench negative]
  NEG --> DET[New detector + autofix rule]
  CLASS -->|judging| CAL[Recalibrate judge<br/>rubric / prompt / examples]
  SKILL --> REGEN[Regenerate candidate]
  DET --> REGEN
  CAL --> REEVAL[Re-eval: all three judges<br/>+ completeness review]
  REGEN --> REEVAL
  REEVAL --> OWNER{Owner verdict}
  OWNER -->|new defect caught| LEDGER
  OWNER -->|accept| POOL[Pool / ship on owner go<br/>labels feed calibration]
```

## Requirements

- R1. **Reference first, device-close first.** Search references
  in order: chibi → pixel / Game Boy / GBA / DS / 3DS → idle
  game → sticker/plush → official/realistic last. First draft:
  four designs, each from a different reference, originals shown
  alongside. Measure proportions from the reference; do not
  eyeball likeness.
- R2. **Two variants every time.** A = skeleton-full (every rig
  action works) and B = likeness-max (closest look, missing
  actions listed). Mouth is selectable: system mouth or fixed
  baked mouth. Defaults: bean eyes + system gloves, except
  contour-traced original arms keep no gloves. Gloves move
  freely up/down/left/right; only arm tubes are omitted — never
  pin gloves to a pivot.
- R3. **Real firmware rendering is the evidence, routed by
  target version.** Declare the candidate's target
  `min_firmware` before evaluating; the evidence must come
  from the render path that target actually runs. Layered
  rendering shipped in the published v1.6.2-beta.43
  prerelease, so for a layered character targeting beta.43+
  the layered production render is the real evidence (with
  `layers=<n>` proof it was taken, flattened fallback checked,
  and legacy byte-identity per I7). For a character targeting
  beta.42 or earlier, firmware warps the flattened image, so
  flattened-path evidence is required and a layered preview is
  supplementary only — a gate must reject layered-only
  evidence for a flattened-path release. The render-path
  contract itself is system design
  ([multilayer-character.md](multilayer-character.md)); this
  rule only routes which evidence counts. Animated GIF
  previews, sampled frames inspected including zoomed crops
  and junction close-ups; re-sample all after a FAIL.
- R4. **Completeness is automatic.** Animation completeness is
  auto-detected and auto-fixed in a detect → fix → re-eval loop,
  never delivered for the owner to spot. Any defect the owner
  finds that eval missed becomes a bench negative + detector +
  autofix rule before the next delivery.
- R5. **Five-round rule.** Iterate minimum 2, maximum 5 rounds.
  Convergence = regions + five junction close-ups pass, no new
  opinions, shrinking change. Delivery = convergence + owner
  acceptance. One character at a time; approval for one never
  generalises to the next.
- R6. **Version-limiting is checked, not defined, here.** How
  a layered character declares itself in-file and in the
  catalog, and how old firmware refuses or falls back, is
  system design ([multilayer-character.md](multilayer-character.md),
  [avatar-pool.md](avatar-pool.md)) — including current status
  such as which catalog version is live. The harness checks:
  file and catalog declarations match exactly, install below
  `min_firmware` is refused or falls back cleanly (never
  renders broken), and a parser-discarded layer silently
  dropping the whole layer set is surfaced as a defect, not
  accepted.
- R7. **Pool discipline.** Generic names in the public pool, no
  franchise names. A character enters the pool only after
  convergence + owner acceptance + junction audit on the real
  render path. Drafts made from pasted reference pixels are
  proof only — never pooled or published; the formal version is
  redrawn as flat-colour layers from traced contours.
- R8. **Handoff after owner go.** Owner acceptance is not
  publication. Sequence: character work delivers the staged
  package (generic id/name, versioned `.mchar`, size/SHA256,
  declared `min_firmware`/capability, junction-audit evidence)
  → Dev, as sole writer of the public repo, uploads the pool
  file and catalog entry in one commit and verifies the live
  catalog matches the file declarations → Test verifies on the
  board through the firmware harness (Store install/select,
  on-device look, frame/heap with the character selected,
  refusal/fallback below `min_firmware`) → only then is the
  character called pooled; a board failure goes to the defect
  ledger and back to character work, never silently patched
  in the pool.

## Invariants

- I1. **Deviations are flagged, never reviewer-accepted.** A
  PASS with unflagged likeness deviations is invalid; scores
  (similarity × completeness) filter/rank only. There is no
  universal similarity score — ranking + lower bound + named
  feature deviations. Eye distance and hand position count;
  system-forced dimensions are exempt.
- I2. **Junctions are where characters break.** Head/body,
  arm/body, glove, tail, and ear junctions get close-ups at
  extreme poses, not just rest. Interior-hole census must be 0
  across sampled poses including extremes; a single-frame gap
  block counts even if the average looks fine. Origin:
  junction gaps found on device, 2026-12-30, after host PASS.
- I3. **Patch minimally; check occlusion first.** Fill the gap,
  never redraw the whole region or reshape an approved face to
  fix a detail. A contour break in the reference may be a hand
  covering it, not a missing chunk. Passed regions are locked;
  erasure needs an outside-target diff.
- I4. **No mouth means no mouth.** Characters without a mouth
  never gain one from voice stamps or actions; readability comes
  from props, eyes, and motion. Face stamps are opt-in by
  declaration, never inferred.
- I5. **Motion limits are spec.** No full bend, hands never
  touch, head rotation within engine limits; appendage roots
  follow bones, gloves carry no extra lines, tail purity/shape/
  junction checked separately, ear–head has no internal border,
  body outline separates the tail, gloves render in front of
  blush.
- I6. **Distinct versioned files.** Every preview/`.mchar` gets
  a distinct versioned name + size/SHA256; verify the delivered
  file's own frames. Generated files are never hand-edited —
  change the generator and regenerate.
- I7. **Old characters keep working.** Engine changes prove
  byte-identity (or explained diff) for legacy flattened
  characters across the pose set before any new-path claim.

## Tests

- Census / interior-hole check over the pose set (freshly
  compiled binary; stale binaries misled before): MAX interior
  = 0 for new characters.
- Legacy byte-identity: pose-set hash vs previous release
  (see [firmware-eval-harness.md](firmware-eval-harness.md) R4).
- Layered load check: layer count actually taken on the render
  path (`layers=<n>` evidence), bad-file fallback to flattened,
  gating refusal below `min_firmware`.
- Junction close-ups + sampled-frame inspection of the animated
  preview: human/agent visual check, recorded with the round.
- On-device look, frame time with the character selected:
  **HARDWARE-GATED** (heap/frame floors in the firmware
  harness; a character that only passes flattened has not
  passed layered).
- Owner acceptance: **HARDWARE-GATED** in the human sense —
  no score substitutes for it.

## For the user's Muse

When asked to make a character: show references beside drafts,
flag every deviation you can see before asking for approval,
name which variant (A/B) and mouth choice is on screen, and
state what the preview render path does and does not prove.
Never pool, upload, or publish a character without the owner's
explicit go.
