# Avatar eval bench protocol

Purpose: bench eval independently of generation. Any eval change
(formula/weight/threshold/metric/floor/rubric) runs this bench
BEFORE adoption, and adoption needs Lin's agreement. Bench result
is reported as confusion vs Lin labels, not just score deltas.

## Labelled set (frozen)

Core: fix12, lfF, mpB, dtA, Bangboo v7, cheeked-mascot v24.
Regression extras: v12cand4 (armpit), v13cand4 (ear detached),
v14cand4 (ear fixed), ED Rein/Lily/Margaret (static feature gate).

Expected verdicts (eval v3, see SKILL.md calibration table):
- fix12 reject/completeness; lfF conditional/similarity;
  mpB + dtA reject/similarity; Bangboo conditional both ≥6;
  v12/v13 reject/completeness; v14 candidate* (stale judge flag);
  cheeked-mascot v24 completeness pass (9.72 on 2026-12-27 bench),
  similarity not rerun — bench must not invent a v24 similarity
  from a carried judge; rerun blind judge to close it.

## Harness

Canonical scripts in `tools/avatar-eval/`:
`similarity_score.py`, `dynamic_score.py`, `validate.py`
(static set → `validation_scores.json`), `validate_dynamic.py`
(dynamic set → `validation_dynamic.json`). Both validators
overwrite their JSON in cwd — run bench in a copy so the frozen
calibration JSONs are not silently replaced:

```bash
cp -r tools/avatar-eval /tmp/evalbench
cd /tmp/evalbench
python3 validate.py           # static: code+feature per case
python3 validate_dynamic.py   # completeness + two-axis verdicts
python3 -c "import json; d=json.load(open('validation_dynamic.json')); \
[print(k, v.get('similarity'), v.get('completeness'), v.get('verdict'), '|', v.get('lin_label')) for k,v in d.items()]"
# cheeked-mascot v24 completeness (single-move white dance GIF, 256x160):
python3 tools/avatar-eval/dynamic_score.py \
  (local sample, not in repo)/sample/cheeked_3record_dance_white.gif cheeked
```

Notes: Bangboo dynamic = mean of 6 per-move GIFs (all6 contact
sheet is invalid input). Signature presets: `dynamic_score.py
<gif> cheeked|bangboo`; per-design root shade declared in
`validate_dynamic.py`. Blind judge is not scripted — fresh
reviewer subagent, rubric in SKILL.md, score + date recorded;
never reuse a judge score across candidate versions without `*`.

## Confusion report (required output)

For each case: expected (Lin label axis) vs bench verdict, both
axis scores, pass/fail per axis. Summarize as:

- correct-axis count / total (label on correct axis, not just
  overall verdict — lfF conditional-similarity vs reject-
  completeness would be a confusion even if overall "not pass")
- false candidate: bench candidate/conditional where Lin rejected
  (worst error; any occurrence blocks adoption)
- false reject: bench reject where Lin passed both axes
- score deltas vs frozen calibration JSONs, with cause
- blind spots exercised: unmeasured signature colours, armpit
  null, rest_detached_px baselined, photo-ref palette

## Versioning

1. Snapshot current eval: `versions/*_eval_vN.*` + README section
   with Lin approval quote/date (v2 2026-12-24 18:35 「改」,
   v3 19:12 「同意」 are the pattern).
2. Proposed change: bench on labelled set, confusion report to
   Lin, wait for agreement. No silent threshold/metric edits in
   generation work — generation optimizes against frozen eval.
3. On approval: bump version, update SKILL.md calibration table
   + this protocol's expected verdicts in the same change, keep
   old snapshots revertible (revert = copy back + re-bench).

## Bench log

- 2026-12-27 (split-out verification, eval v3 unchanged):
  `validate_dynamic.py` in /tmp copy reproduced frozen table
  exactly — fix12 8.74/1.71 reject, lfF 6.95/9.64
  conditional, mpB 5.67/9.92 reject, dtA 5.98/8.14 reject,
  v12 7.52/1.75 reject, v13 7.52/3.98 reject, v14 7.52/9.56
  candidate*, Bangboo 7.35/9.66 conditional. Correct-axis 8/8,
  false candidate 0, false reject 0. cheeked-mascot v24 dance GIF
  completeness 9.72 pass (similarity not rerun).

## Lean tail junction negative (Charmander C5, Lin 2026-12-27)
C5 passed census/gapfill yet lean t=6.6 tail swung away (rigid gain 0.25 counter-rotation), white wedge at root, thin flame neck pinch, detached=1 dismissed. Metric required: in lean window t=5.2-7.4, tail-body contact length, white gap px in junction bbox, detached component size, tail neck min width; any detached>0 or junction white wedge = flag, zoom sheet mandatory. C5 = negative bench case, C6 (gain 0.05, deeper root wedge, thickened neck, detached 0) = positive.
