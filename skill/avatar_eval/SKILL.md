# Avatar Eval — similarity × completeness (standalone bench)

Detection only. Generation lives in `avatar_generation_system`;
base character process in `character_creation`. Split out
2026-12-27 (Lin: 「分出来吧，这样eval可以单独bench」) so eval can
be benched/versioned independently of how a candidate was made.
Any candidate — fit, pixel import, multi-layer, hand-drawn — is
scored the same way here.

Canonical code (read originals before reusing numbers/formulas):
- `tools/avatar-eval/README.md` (eval v1→v3,
  calibration tables)
- `similarity_score.py`, `dynamic_score.py`,
  `validate.py`, `validate_dynamic.py`,
  `validation_scores.json`, `validation_dynamic.json`
- snapshots `versions/*_eval_v{1,2,3}.*`
- Bench protocol: `references/bench-protocol.md` in this skill.

## Governance (Lin, non-negotiable)

- **Eval framework changes need Lin's agreement** (2026-12-24
  「eval框架的更改需要我同意」). Thresholds, formulas, weights,
  metrics, signature floors, judge rubric: propose + bench first,
  change only on Lin's go. Iteration/generation framework may
  self-change versioned/revertible — that freedom does NOT extend
  to eval.
- Every eval version is snapshotted (`versions/*_eval_vN.*` +
  README section) and benched against the labelled set before use
  (see bench protocol). A version that flips a Lin label to the
  wrong axis is not shippable, whatever it does to new candidates.
- **Scores are a filter, Lin's eye/labels win.** Only Lin accepts
  deviations. High score ≠ acceptance; never present passing/
  ready/more-alike while withholding flags. Approval is scoped to
  what Lin validated, one character at a time.
- A stale judge score, stale binary, or reused filename invalidates
  the result. Fresh run, versioned candidate name, verify from the
  delivered file.

## Two axes, overall = min

Eval v3 (Lin approved v2 2026-12-24 18:35 「改」, v3 19:12
「同意」). **Overall = min(similarity, completeness).**

| verdict | rule |
|---|---|
| candidate | similarity ≥7.5 AND completeness ≥6 |
| conditional | similarity 6.0–7.5 AND completeness ≥6 (flags to Lin) |
| reject | either axis <6, OR feature checklist <6 |

Either axis <6: do not present as candidate; iterate/escalate
with defects stated. Static-ok/dynamic-broken and
dynamic-ok/unlike are both rejects/conditionals on their own axis
— that split is the point (fix12 vs lfF/mpB/dtA).

## Axis 1 — Similarity (static likeness)

`similarity_score.py ref candidate [features.json]`

1. **Code**: foreground mask (corner-bg distance, edge-only floor
   removal, nearby appendages kept, hole fill) → silhouette IoU
   after bbox normalization (128²), palette histogram, aspect.
   `code = 10·(0.5·IoU + 0.3·palette + 0.2·aspect)`.
   `code_valid=false` if ref foreground >85% (full-bleed photo:
   mask unreliable → feature+judge only, flag it).
2. **Measured feature checklist** (load-bearing): JSON 0/0.5/1 per
   identity feature from measured ratios vs ONE reference (ear
   length/tip, cheek Ø/inset, tail blade/root/steps, body w/h +
   profile, eye span/height, hair, mouth position, glove
   outline/height…). `code+feature = 0.5·code + 0.5·feature`.
   **Feature <6 = identity reject regardless of final** (all
   Lin-rejected calibration cases 4.29–5.71).
3. **Blind LLM judge** (fresh reviewer, no builder conclusions,
   no prior verdict): silhouette/proportions 30%, face 25%,
   signature features 25%, colour/outfit 20% → /10, feature-by-
   feature scorecard (match / minor / deviation) vs reference
   side-by-side. **Final similarity =
   0.5·(code+feature) + 0.5·judge.**
4. **System preferences are DEFAULT and exempt from penalty**:
   bean/dot eyes, cream gloves (replacing native hands/claws/paws),
   w-mouth shape (Lin: 「豆豆眼没关系」; 2026-12-27 「默认可以用
   豆豆眼和手套」). Judge rubric must state the exemption and must
   NOT reward native claws/arms over gloves. Conversely, absence
   of gloves / native-hand substitution without a Lin-approved
   exception is a flagged deviation. Still scored: eye
   span/position, glove outline/height/presence, mouth position.

Known failure modes: code-only overrates silhouette-close/
identity-wrong (mpB IoU 0.71); judge-only overrates (ED Lily 7.0
vs Lin reject); photo refs drag palette/aspect and inflate IoU
(Bangboo palette 0.110 vs figure photo — feature+judge carry it,
flag); pixel import inflates static (fix12 8.74 vs Lin
「勉强可以」). Single-judge variance is large (7.7 vs 5.6 same
family) — rerun judge on finalists; carried-over judge scores
must be marked `*` and do not make a candidate (v12–v14 7.52*).

Reference discipline (multi-keyword pull, Lin 2026-12-27):
pull references via different keywords (pixel / chibi Q版 / 3DS /
idle / Game Boy / plush-sticker), reference sheet labelled by
form; judge/feature compare to chosen primary device-close form.
First-draft 4 variants each get eval scores for user choice;
  4 drafts from 4 different references (Lin 2026-12-27 「四个设计来自四种不同的reference」): face geometry per reference, face-zoom diversity check; identical template faces = redo. Actual reference images (not just labels/descriptions) must accompany the 4 drafts: labelled ref-vs-design sheet, each design beside its own reference on white, with source links (Lin 2026-12-27 「对应的原图也给我看看」).

scores inform, user picks direction.
Reference discipline: real reference art always; prefer a form
close to device capability (Lin, 2026-12-27) — character's own
chibi/Q版/ED form first, then pixel sprite (Game Boy/GBA/DS/3DS),
idle-game/chibi mobile form, flat sticker/plush; general official/
realistic art last. Judge and feature ratios compare against the
CHOSEN device-close form, not canonical full art; brief must record
reference form/source and form-introduced deviation. One reference
= one measurement basis. Charmander measured from Sugimori art
scored 6.38 — wrong reference form, not only wrong drawing.

## Axis 2 — Completeness (dynamic, full-image)

`dynamic_score.py dance.gif [preset]` — sampled frames (every
6th, 256×160), lean window 40–56% of cycle. Input must be a
single-move GIF; contact sheets are invalid input.

Base penalties: speckle (splat noise), small detached components
outside main bbox, glove-outline ratio (pale glove boundary vs
dark outline; low = glove melts into body), **armpit gap**
(lean glove/torso notch; census misses open notches).

Full-image additions (v3, Lin 「这些应该全图检测」 — whole frame,
no named spots):
- **Signature persistence**: per-character declared signature
  colours + occlusion floors (e.g. cheeked mascot iris/cheek/glove 0.85,
  root 0.45; root shade is per-design, must be declared).
  Rest-absent colour (<20px) = unmeasured, pen 0, **flagged blind
  spot** — undeclared feature is unmeasured.
- **Large detached**: excess over rest baseline (Bangboo label
  pill ~1000px at rest baselined away; report `rest_detached_px`
  so rest-detached parts are not hidden). Catches ear-root
  detachment census misses.
- **Notch growth**: flanked bg runs in fg bbox, lean vs rest.
  Cannot fully separate legit negative space from junction gaps
  — sampled zoom still required.
- **Holes**: enclosed bg excluding floor-touching components.

Completeness ≥6 pass. Dynamic score measures warp cleanliness,
not motion quality (pacing/freeze not scored — judge/reviewer).

## Hard gates outside the score

- **Census interior = 0** every sampled pose incl. deep-lean
  window (freshly compiled checker, exact command+output naming
  the character; bare "census 0" is not evidence). Census alone
  is not sufficient: open gaps, large detached parts, style
  defects are invisible to it.
- **Flicker ≤1.25× Ana, loop ≤1.3× per move, cheek ≥230** where
  applicable (Lin-kept animation gates).
- Rest identity 0px diff where claimed; mask one connected
  component at rest; loop seam no snap; light-background
  readability.

## Sampled-frame inspection (mandatory, not a metric)

Every animated preview: contact sheet across whole loop +
worst-metric/lean/arm-raise/stretch windows, each frame inspected
for mask leaks, tearing, shear, detached parts, face-stamp
artifacts, ground penetration. **Zoomed crops**: appendage roots
follow their bone (tail root, ear roots), glove outlines no extra
rendering lines, all junctions (armpit, ear-root, tail/body,
foot/body), signature features persist (ear black tips).
Reviewer independently re-samples from the delivered GIF.
**Re-sample all after FAIL**, never only the flagged spot.
White-background rest/lean views for outline/junction checks —
conversion must replace exact background colour only + NEAREST
(threshold whitening once ate near-black ear tips and faked a
defect). GIF generated but not frame-inspected is not deliverable.

## Calibration set (Lin labels, frozen)

| case | similarity | completeness | verdict | Lin label |
|---|---:|---:|---|---|
| fix12 | 8.74 | 1.71 | reject (completeness) | static barely / dynamic fail |
| lfF | 6.95 | 9.64 | conditional (similarity) | dynamic ok / unlike |
| mpB | 5.67 | 9.92 | reject (similarity) | dynamic ok / unlike |
| dtA | 5.98 | 8.14 | reject (similarity) | dynamic ok / unlike |
| v12cand4 | 7.52* | 1.75 | reject (completeness) | armpit gap |
| v13cand4 | 7.52* | 3.98 | reject (completeness) | ear detached |
| v14cand4 | 7.52* | 9.56 | candidate* (judge stale) | ear fixed |
| Bangboo v7 | 7.35 | 9.66 | conditional, both ≥6 | both pass |
| cheeked-mascot v24 (3-record) | not rerun (prior conditional; head approved by Lin 2026-12-26) | 9.72 (bench 2026-12-27, white dance GIF) | completeness pass; similarity pending rerun | 「这个可以了」 (head) |

`*` = similarity carried from v12 judge, not rerun — flagged.
ED trio (Rein/Lily/Margaret) similarity feature-gate rejects are
in `validation_scores.json` as extra static calibration.

## Reporting a candidate

Both axis scores + overall=min + verdict, feature scorecard,
judge score + date (fresh or `*` carried), census/flicker,
sampled-frame + zoom evidence, unmeasured/blind-spot flags
(signature colours absent, armpit null, photo-ref palette),
flagged deviations, device-unverified stated plainly. Explanations
detailed and newcomer-readable in Lin's language; status spare,
why full.


**Reference quality gate:** score references pre-generation (device-close/front/full-body/face/clean-bg/silhouette/resolution/occlusion/palette rubric in avatar_generation_system §1.3b); >=8 primary, <6.5 reject, side/head-only/clutter hard-reject. Log rejected refs too — they are OPD teacher-label data (fixed-budget generation+eval per ref, student distills reference quality; see avatar_generation_system §1.3b).

**Reference ranking (Lin, 2026-12-27):** ranking scope for now — pull ~100 refs, score, dedupe, MMR-select diverse top4 (max 1/form); absolute calibration later. Pipeline `(local reference-quality workspace, not in repo)/rank_refs.py`, detail in avatar_generation_system §1.3b.

## Junction/landmark checks (Lin 2026-12-27, C3 misses)
Eval missed tail-root white gap, gloves over kept arms, wrong eye position because: census counts enclosed interior only (open gap invisible), detached threshold ignored 1px/small, similarity code proxy palette/IoU insensitive to landmark shift, judge not given landmark overlay, glove exemption rewarded gloves even when arms present.
Mandatory now: (1) junction gap scan at tail/ear/glove roots in rest+lean zoom, any white separation = fail; detached max reported, >0 flagged; (2) eye/mouth landmark centroid delta vs reference (stage px), >3px flag; (3) arm/glove duplication: if reference arms kept, gloves forbidden; gloves default only parametric/no-arms. Bench must include C3 as negative case.

## Completeness auto-detect + auto-fix loop (Lin standing rule, 2026-12-27)

「animation completeness应该是自动检测自动解决的。以后我再发现有问题的都需要反馈系统修复eval」

Completeness is not a report-only score. Every candidate runs:
**detect → auto-fix → re-eval → repeat until pass or escalate.**
Delivering a known completeness defect for Lin to spot is a process
failure, not a flag.

### Detect (all poses, full image, not rest-only)
Census interior, detached components (any size, max reported),
junction white-gap scan at every appendage root (tail/ear/glove/
arm/leg) in rest + lean/bow/wave/stretch windows, lean tail-body
contact length + tail-neck min width, armpit notch, signature-colour
persistence, eye/mouth landmark centroid delta vs reference,
arm/glove duplication, glove outline, speckle, notch growth,
flicker, ground penetration. Open gaps count — census alone misses
them (C3/C5 lesson).

### Auto-fix catalogue (apply without asking, then re-eval)
- Junction white gap / lean separation → deepen+widen root wedge
  hidden under body, clip to body mask; reduce rigid bone gain
  (e.g. tail 0.25→0.05) / move pivot into body.
- Detached appendage → root pad / flare into body union outline,
  gain reduction; never accept detached>0 as "small".
- Thin neck pinch → dilate 1px + re-outline 2px.
- Eye/mouth landmark delta >3px → reposition stamp to reference
  dark-component centroid, not template position.
- Gloves over kept arms → remove gloves (arms kept = no gloves;
  gloves default only parametric/no-arms).
- Armpit notch → complete body layer under glove/arm (multi-layer),
  pad clipped inside body outline as interim.
- Ear-root wedge → ear+head union outline, no internal border,
  direct attach no flare diffusion.
- Speckle/outline fragmentation → 2px Euclidean outline, layer
  separation; if engine forward-splat limit, escalate with evidence.
Each fix: diff confined to intended region, rest identity checked,
full re-eval (not only the fixed metric — fixes regress neighbours).

### Loop bounds / escalate
Iterate until completeness ≥6 AND census0 AND detached0 AND no
junction gap AND landmark delta ≤3px, or max 5 auto-fix rounds /
same defect survives 2 different fixes → escalate to Lin with
defect, tried fixes, scores. Similarity defects are NOT auto-fixed
away by completeness fixes; both axes reported.

### Lin-found defect feedback (mandatory, before next delivery)
Any defect Lin finds that eval missed becomes, in the same task:
1. a bench negative case (named, with the failing artifact),
2. a detector that fails on that case and passes on the fix,
3. an auto-fix catalogue entry (or explicit "no auto-fix, escalate"
   with reason),
4. skill text updated (avatar_eval + generation + character_creation).
No delivery of the next candidate until 1–4 done. Eval-framework
scoring changes still need Lin agreement; adding a detector for a
Lin-found defect is required, not optional.

### Audit gaps (2026-12-27)
Known blind spots to close in order: open junction gaps (detector
added C3, lean contact added C5/C6 — verify scripted, not prose);
detached small-component threshold; landmark delta scripted vs
manual; arm/glove duplication scripted; tail-neck width; signature
colours absent at rest unmeasured; notch vs legit negative space;
judge without landmark overlay. Prose-only checks count as gaps
until a script/bench case proves they fire.
