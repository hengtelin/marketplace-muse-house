# Iteration framework governance (Lin 2026-12-24 09:08 PST)
「eval框架的更改需要我同意。迭代框架你可以自己propose自己改但是需要有版本这样可以revert。你每进行二十轮就自己看看迭代框架的效率，要不要更新迭代框架」

- **Eval framework FROZEN**: tools/avatar-eval/ (similarity_score, dynamic_score, thresholds static>=7.5 dynamic>=6, feature<6 reject, overall=min) — no changes without Lin approval.
- **Iteration framework** (this dir: renderer primitives, search, objective proxies, dynamic-in-loop) may self-propose/self-modify, each version snapshotted in versions/fit_vN.py, revert = copy back.
- **Every 20 rounds**: efficiency review (score gain/round, feasible-rate census0, judge delta, wall time) recorded below; update framework if plateau.

## Versions
- v1 fit.py mixed-ref targets, static 7.80 judge 5.7-5.9 false pass.
- v2 fit2.py structural body + defect features, static 7.91 judge 6.9 final 7.40, census 278.
- v3 fit3.py ellipse head/belly, glove rigid bone, 64 gens static 7.93 census0 dynamic9.66 judge FAIL (cat head, slab tail).
- v4 fit4.py (2026-12-24): width-profile body (crown_hw actually used — v3 bug: crown_hw in ratios only, never rendered), stepped lightning tail polygon + brown root, judge-defect features weighted, crossover+niching search, pocket-zone channel penalty, tail bone gain sweep.
  - v4a static 8.21 IoU.756 census460; v4b bigger tail/dome static7.92 census849 gain.45 / census0 gain0.0.
  - Revert: cp versions/fit_v3.py fit4.py (or use fit3.py directly).

## Why 64 gens didn't converge (v3 diagnosis)
1. Objective mismatch: judge defects (head shape, tail steps, root) not in objective; optimizer gamed proxies (crown_round from unused param).
2. Renderer primitives insufficient: ellipse-union body = flat crown cat head; 3-rectangle tail = slab, no steps.
3. Single-objective elitist search: top-4 breeding, 45% mutation all params, shrinking step -> premature convergence, diversity loss.
4. Dynamic post-hoc: static optimum in census-infeasible region; manual sweeps after.
5. Judge variance (7.7 vs 5.6) single judge, no ensemble/rubric anchor.

## 20-round efficiency review (v4, rounds 1-24: 14 search gens + 10 dynamic sweeps)
- Static gain: 6.49 -> 7.92 in 14 gens (~0.10/gen, still rising at end, no plateau).
- Feasible rate: census0 only at gain0.0 or tail_dx30 (tail hidden) — dynamic feasibility is bottleneck, not static search.
- Judge delta: pending blind judge v4 vs v3.
- Wall: ~38s/search, ~9s/dynamic emit+census+gif.
- Decision: next framework update = dynamic-in-loop elite census (evaluate top-8 diverse elites each ~5 gens, penalize census>0 in objective), bone gain/pivot as search params, tail primitive = broad diagonal blade polygon (ref blade is broad rectangle, v4 zigzag too thin), head primitive = dome+cheek distinct from belly. Do NOT change eval.
- v5 fit5.py broad-blade tail attempt: IoU 0.845 static 7.44 root_vis 0. Blind judge v4 likeness6.8/animation6.2/cute7.4 FAIL vs v3 6.2/4.3/7.0 FAIL — v4 improvement real, blockers narrow body, cheeks inset, tail thin pointed, feet nubs, lean glove float/floor penetration.

## v6 (2026-12-24, Lin 「继续吧」+ layering question)
- Head primitive: dome crown + cheek bulge + chin pinch; ears parallel sides
  point near tip; tail explicit stepped lightning polygon, brown root drawn
  AFTER body but only outside body silhouette (root_vis 0 -> 0.06); yellow
  outlined gloves (cream judged wrong); cheeks at silhouette edge.
- LAYERING (Lin: body layer front should occlude tail overlap): fit rest
  already stamps tail first, body over it (idx+msk occluded). Engine warp:
  tail rigid bone z=-1 splats first, main figure (body) splats over, ears/
  gloves z=1 last (rig_cycle_engine.c splat_figure). BUT forward-splat holes
  in body splat let tail inner-edge outline/brown show through inside body,
  and occluded tail pixels do not exist in single-layer rest sprite, so
  tail rotation (gain>0) opens an enclosed pocket (census). Fix in fit:
  suppress tail inner-edge outline within 8px of body; tail_gain in search.
- Dynamic-in-loop: census top-4 diverse elites every 5 rounds (compile+run
  ~11s each). 20 rounds: static 6.32 -> 8.60 (IoU 0.814 feature 9.24),
  census elites 133-443 all FAIL. Best gain0.37 census333, gain0.15 census211,
  gain0.0 census0, dynamic_score 9.91.
- 20-round efficiency review v6: static gain +2.28/20 rounds, no plateau
  until r14 (8.54->8.60 r14-19 plateau). Feasible rate 0/12 elites.
  Root cause: tail_gain invisible to static objective + census penalty on
  elites not inherited by children (static recomputed) -> search cannot
  select feasible bone params. Wall ~294s/20 rounds.
- v7 fix (versions/fit_v7.py, revert cp versions/fit_v6.py fit7.py):
  tail_gain proxy penalty 1.5*gain in objective, gain range 0-0.35,
  census penalty inheritance cache (distance-weighted) for children.
  Eval unchanged.
- v8 (judge FAIL likeness5.0/animation5.5 on v6: narrow column body, hollow
  ring gloves, slab tail, clustered eyes, short thick ears): wide-body
  targets/ranges, pale-yellow glove fill + thinner outline, deeper tail
  notch, eye_span target 0.50, ear_len 0.70. 20 rounds static 8.09
  IoU0.819 feature8.15, census0 elite at r10 (gain proxy + inheritance
  works: census 83-131 vs v6 133-443), dynamic_score 9.28, gain0.
  Body_wh still 0.789 vs target 0.90 (IoU pulls narrow) — judge/code tension.
- v9 feature-weighted objective: 20 rounds, seed (v8 best) never beaten,
  plateau. Total v6+v8+v9 = 60 search rounds, judge still FAIL
  (v8 likeness6.8/animation7.0/cute8.2, final static 7.45 conditional,
  dynamic 9.28 census0). Escalate per Lin 50+ rule. Best = v8 cand0.
  Remaining tension: code IoU rewards narrow body (0.789) vs judge wide
  squat body; tail gain must be ~0 for census0 (no independent tail sway);
  legacy face, device unverified, not pushed.

## v10-v12 (2026-12-24 late, 60 new rounds; eval FROZEN, untouched)
- v10 fit10.py (versions/fit_v10.py): tail primitive rebuilt from ref-traced
  polygon (broad diagonal blade, top above crown, two concave lightning
  steps, broad brown root band connected stem->body, tail behind body);
  ears longer/thinner tip_frac 0.22-0.35; dome crown; lower_hw~belly (no
  taper-in); gloves overlap torso (contact scored); cheeks at edge bigger;
  feet ref stance + definition ring; body_wh corrected to max(head,waist,
  belly,lower) (v8 ratio ignored waist, its widest point). Search: NSGA-II
  Pareto implemented in-file (cma/pymoo not installed) over code |
  judge-defect features | feasibility. Ref-measured: body_wh ref ~0.67,
  ear_len ~0.54, cheek_d ~0.187, glove centre at body edge, root stage
  x77-90/y108-126 -- judge "chubby 0.90" target kept as Pareto objective
  0.80, not forced.
  - 20 rounds, wall 65.7s: code 8.11->8.42, judge_feat 7.76->9.14,
    knee cand0 code8.16/judge8.81/IoU0.834 census0 dynamic9.92.
  - Efficiency review v10: knee plateaued r6-r15 (same individual);
    census penalty inheritance too weak (cand1-3 census 75-109).
- v11 fit11.py: crown dome+, ear-base flare, belly curve, blade
  parallelogram, root covers stem triangle, glove thumb, census-in-loop
  2 elites stronger penalty. 20 rounds wall 73.9s: code->8.50,
  judge_feat plateau 8.78, knee census87.
  - Root-cause: brown root on tail-bone mask (M_FOOT) diverges from body
    warp in lean -> pocket x80-87/y123-139. Fix: root mask=M_BODY
    (hip-attached). cand0/1 census 87/82 -> 0/0. cand1 code8.14/
    judge8.85 census0 dynamic10.0.
  - Efficiency review v11: judge_feat plateau, code still rising;
    census penalty inheritance corrupted feas objective (front inflated).
- v12 fit12.py: dome+, ear base wider, blade tip sharper, thumb visible,
  census penalty moderated, knee code>=7.9. 20 rounds wall 74.1s:
  code->8.51, judge_feat->8.98, census elites mostly 0, BUT knee changed
  after last census check: top4 census 75-125 FAIL, cand4/5/7 census0.
  - Best census0: v12cand4 code8.19/judge_feat8.66/IoU0.832 census0
    dynamic10.0 speckle0.43; v12cand5 code8.31/judge8.59/IoU0.846
    census0 dynamic9.54; v12cand7 code8.26/judge8.50 census0 dyn9.99.
  - Eval feature checklist (conservative, feature_checklist_v12.json):
    cand4 feature7.50 combined_code_feature7.84 -> blind judge >=7.16
    needed for final >=7.5. cand5 feature6.56 combined7.44.
  - Efficiency review v12 / 60-round trajectory: code 8.09(v8)->8.51 max,
    judge_feat (new proxy, not comparable to v8 feature) ->8.98, census0
    achievable but FRAGILE (small param changes flip 0<->125; pocket
    sources: root mask class, glove-thumb/cheek junction). Next framework
    step if continuing: census-verify final Pareto front (not just knee)
    before selection; renderer primitives plateauing (crown flat-ish,
    blade arrowhead, root blocky, glove oval, feet bumps) -- judge
    likeness now the binding constraint, not search.
- FLAGS: blind judge NOT run (subagent depth 2/2, cannot spawn child
  judge) -- pass NOT proven; parent must spawn fresh blind judge on
  v12cand4 (ref + candidate + dance GIF, no verdict context).
  tail_gain=0 (no independent tail sway, census requirement), legacy
  face, device unverified, not pushed. Static_cf proxy (old targets)
  ~6.1 is NOT comparable to v8 8.09 (ratio definitions corrected);
  use code + feature checklist + blind judge per frozen eval.

## v13 layer fixes + eval v2 (2026-12-24 18:26-18:35 PST)
Lin: tail/body needs body outline separation; glove layer front of cheek;
lean right armpit gap; white bg. Then: armpit gap must be in dynamic
check; eval split similarity vs completeness approved 「改」.
- Confirmed all three on white bg (v12cand4_layercheck_before_white.png):
  tail inner outline was suppressed with no body line (yellow merge);
  cheeks stamped after gloves (red over glove); lean f144/165 right
  armpit white notch.
- Root cause armpit: RIG_RIGID_MAX=4, v12 bones ear,ear,tail,gloveL,
  gloveR = 5 -> gloveR silently legacy ARM transform, diverged in lean.
- Fix (fit13.py / versions/fit_v13.py, dynamic_check13.py): body-edge
  outline line where tail behind body (body/face mask, warps with body);
  cheeks before gloves (glove front); armpit pad ARM-mask arm connector;
  bones ear_pair (one bone both ears, gain0.65; gain0.3 census41) +
  tail + gloveL + gloveR parent pelvis gain0.45, padlong.
  Trade-off: ears sway together, no counter-sway (4-bone budget).
- v13 final: code 8.16 IoU0.827 census0 completeness10.0 armpit lean
  15/5.2 (v12: 91/59.1, completeness 6.0). White sheet/dance delivered.
  Residual: small bay under right glove in extreme lean still visible
  zoom; judge not rerun; device unverified; not pushed.
- Eval v2 implemented in character-similarity-20261224 (similarity vs
  completeness, overall=min, armpit in completeness), calibration rerun
  all labelled cases, README updated, versions/*_eval_v1/v2 snapshots.

## v14 (2026-12-24 18:54 PST, Lin: ear black gone + ear-root gaps, full-image detection)
- Black-tip loss was white-bg conversion eating IRIS (16,16,8); exact-bg
  replacement + NEAREST only. Rest panel direct-render vs lean converted
  inconsistency was the missed clue; eyes white too.
- Real defect: v13 ear_pair gain 0.65 -> left ear detached 771px in lean.
  Census/dynamic_score/armpit all blind (open gap, large fragment, wrong ROI).
- New iteration check `fullimage_check.py`: whole-frame signature ratio,
  holes, detached any size, flanked notch, bridge erosion, closing gap.
- v14 candidate: ear_gain 0.15 + ear_flare 5; detached max 6, census 0,
  eval-v2 completeness 10.0, code 8.17. Snapshot versions/fit_v14.py.
- Eval v3 full-image proposal in EVAL_PROPOSAL_FULLIMAGE.md -- NOT applied,
  needs Lin approval + labelled-case calibration.

## v15-v17 (2026-12-24 20:31 PST Lin asked to keep iterating on the character; eval v3 frozen)
- Judge rerun v14cand4 (fresh blind): likeness 6.9/animation 5.5/cute 7.5 FAIL
  (was 7.2) -> similarity 0.5*7.84+0.5*6.9=7.37 conditional, NOT candidate.
  Defects: rectangular column body, flat crown, slab tail weak steps, root
  rectangle tag, cheeks occluded by gloves at cheek height, lean notch/
  floor penetration/foot smear.
- v15 fit15.py (versions/fit_v15.py): cosine-interp body profile (round
  transitions), deeper tail steps, thinner ear taper, eye_span target 0.44,
  side_curve/bottom_round judge features. 20 rounds: code 8.02->8.46,
  judge_feat 8.37->8.55, census elites 0. cand0 code8.19/judge_feat8.60
  census0 completeness9.68. Efficiency review: plateau r7-r16 knee same;
  census feasible now (root M_BODY fix), bottleneck = judge likeness.
  tail_gain sweep cand0: 0.05/0.1 census21/22, 0.15 census0 completeness
  8.55 detached100, 0.3 completeness7.53 -- gain feasible but costly.
- v16 fit16.py (versions/fit_v16.py): dome crown profile, waist narrow/
  belly low, tail stem narrow, root shorter, feet bigger. 20 rounds:
  code->8.47 judge_feat->8.68 BUT top census 97-131 (pocket returned);
  census0 cand7 code8.31/judge_feat8.12 completeness9.14, cand9 code8.40
  completeness8.60. Efficiency: judge_feat targets stale (root_h/bottom_
  round), census fragility is main cost; verify whole front before select.
- v17: cheek up 3 + glove down 7 + glove_ry-1.5 (cheek full circle, glove
  below cheek, glove still front layer). candb code8.28 IoU0.850 census0;
  tail_gain0.15 completeness9.59 (gain0: 8.48, holes pen) detached22,
  signature iris.883 cheek.848 root.456 glove.930. Snapshot versions/fit_v17.py.

## v18 tail fix (2026-12-24 21:37 PST Lin: fix tail first, body outline preserved in lean/side)
- Tail primitive rebuilt two-segment offset: broad upper blade shifted
  left, horizontal bottom step at y~92 (silhouette width jump), narrower
  stem shifted right tapering to hip, small slanted brown root band
  mostly hidden behind body (root_w11/root_h11, root_vis 0.037; was
  23x20 rectangle tag). Inner edge overlaps body: deep inner step
  attempt created enclosed pocket holes=108, rejected.
- Body outline: sep band inset2+width3 inside body edge along whole
  tail zone, excluding cheek/glove front layers; tail inner outline no
  longer suppressed; tail_gain 0.15->0.05 (gain0.15 tail sweep ate cheek
  signature 0.784, gain0.05 cheek 0.973).
- Rejected variants: sep_w8 (rest band ugly thick, lean fragments only),
  sep on M_ARM glove bone (census95), tail channel dx-4/-7 (holes,
  completeness down), sep_w4-6 (no lean gain).
- v18candb: code8.19 IoU0.832 census0 completeness8.19 (eval v3 rerun;
  note v17candb reruns 8.55 same scorer, not 9.59 previously reported --
  detached_large 0.81 is shadow ellipse rows150-151 in both).
  Signature all pass iris.918 cheek.973 root.554 glove.934.
- FLAG: extreme lean (f165) body outline still fragments to speckle
  below glove; cheek/glove + tail top outline carry separation.
  Authoring-only limit: forward-splat shear + gapfill majority-yellow
  erases thin contour; durable fix is engine-side (outline-aware
  gapfill / inverse renderer / contour redraw), not character params.
  Blade still slab-top, body rectangular, legacy face, device unverified.

## v19 tail shape traced (2026-12-24 21:47 PST Lin: tail shape wrong)
- Ref crop measured/mapped to stage (scale 150/976, centre x610->128):
  upper blade diagonal parallelogram west tip (39,71), top tip (50,49),
  bottom edge to concave notch (72,94), middle segment southwest point
  (66,108), stem to brown root (80-91,119-135). v18 paddle x26-98/y40-92
  was far too wide/tall/rounded -- two-segment offset was still a slab.
- v19 fit19.py (versions/fit_v19.py): tail polygon exactly those vertices
  + stem extension to root, inner overlap x99 behind body front layer,
  sep outline band retained. Candidate tail_s1.03/tail_dx-1.
- v19cand: code8.40 IoU0.870 (v18 8.19/0.832) census0 completeness8.42
  eval v3, signature all pass (iris.886 cheek.990 root.490 glove.934),
  detached_large pen0.81 shadow ellipse as before.
- FLAG: extreme lean tail reads horizontal blade, notch point merges,
  body outline below glove fragments to speckle, brown root mostly
  hidden in lean; body rectangular/crown flat unchanged; legacy face,
  device unverified, not pushed.
- Judge on first v19: likeness6.2/animation6.4/cute7.8 FAIL, tail still
  read paddle (notch hidden by glove). Deepened notch (76,92), middle
  point (62,112), narrower blade/stem: zigzag step now visible left of
  glove. Final v19cand code8.37 IoU0.868 census0 completeness8.34.

## v20 unified outline width (2026-12-25 Lin: lines inconsistent thick/thin)
- Audit: ref scaled to stage 150px dark-run median 2.0px. v19 causes:
  global outline 3x3 Chebyshev erosion x2 (2px vertical, ~2.8px diagonal,
  ear/tail horizontal runs 4-6px); cheek ring 1.2, glove 1.7, thumb 1.2,
  foot 1.6; tail/body sep inset2+width3 stacked on outline = 5px left
  body band; ear-tip IRIS + armpit pad M_ARM excluded (missing line);
  brown root inner edge no outline.
- v20 fit20.py (versions/fit_v20.py): Euclidean EDT outline OW=2.0 all
  angles; cheek/glove/thumb/foot/root rings 2.0 (outer dims kept, fills
  shrink); sep_total=2.0 (sep3 tested: completeness 7.06 vs sep2 7.13,
  rest band thicker, rejected); pad outlined; tip_outline=0 (OUT band over
  tip shrank IRIS, signature pen 1.09; black tip edge itself is the line);
  tip_frac 0.295->0.34 recovers iris lean ratio 0.795->0.836 (flagged vs
  ref 0.29).
- v20cand (fitv20tip34): code8.37 IoU0.868 census0 completeness8.33
  eval v3 (v19: 8.37/0.868/0/8.34), speckle 2.49/lean2.33 (v19 3.69/4.22),
  armpit lean 0, signature iris.836 cheek.974 root.483 glove.952.
- Blind judge: outline rest 7.5 (clear improvement), lean 4.5; likeness
  6.0/animation5.0/cute7.0 FAIL (square body, tail slab, lean breakdown;
  judge tail-colour claim wrong: ref tail is yellow+brown root).
  Similarity 0.5*8.25+0.5*6.0=7.12 conditional, overall min 7.12.
- FLAG: lean outline still fragments/merges (forward-splat engine limit),
  diagonal stair-step, cheek/body outline merge right, legacy face,
  device unverified, not pushed.

## v21 body completeness lean gaps/growths + layering reflection (2026-12-25 Lin)
- Audit v20 lean f144/165/192 white zoom: right hip notch+protruding nub
  below glove, jagged hip growth, foot/floor smear, left-lower speckle,
  ear-root notch, cheek/glove merge. Census0/completeness8.33 missed
  open silhouette defects (not enclosed holes).
- Authoring fixes that worked: armpit pad M_ARM->M_BODY + clip pad to
  body dilated2 (pad protruded past silhouette, warped ARM vs torso);
  feet M_FOOT->M_BODY (foot bone lift dragged lower body line/smear).
  v21combo2: code8.39 census0 completeness8.97 (v20 8.33), holes pen
  0.24->0.04, detached_large 0.84->0. Rejected: face_bot92 census77,
  ear_root_pad census51, no-pad/small-pad completeness8.25.
- WHY layered drawing still interferes: authoring is layered, storage
  is NOT. .mchar/engine holds ONE rest_idx + ONE rest_msk (rig.h);
  draw() stamps tail->ears->body->feet->root->pad->cheeks->outline->
  gloves into one array, later stamps OVERWRITE earlier pixels.
  Occluded pixels cease to exist: body under glove/cheek, tail under
  body, ear root under crown have no texture/mask to reveal when the
  front part moves. Mask is per-pixel single bone: adjacent body
  pixels split FACE/BODY/ARM/FOOT/rigid get different transforms in
  lean -> seams open (gap) or overlap (growth). Forward splat rounds
  each source pixel to one target: rotation/shear leaves holes,
  collisions overwrite by z-pass order only for rigid bones; gapfill
  majority-colour then invents pixels (speckle/protrusion) and eats
  thin outline. Body underlay double-draw only reconstructs M_ARM
  rows from M_BODY edges (our upper body is M_FACE) -- partial fake
  underlay, itself a growth source. Pads are authoring fake underlay
  flattened into the same layer, so pad vs glove vs torso still fight.
- True layered fix (engine/gadget scope, proposal): multi-layer rest
  in .mchar (per-layer idx/msk/bone/z, COMPLETE occluded shapes:
  full body under glove/cheek, full tail behind body, full ear),
  inverse-warp each layer, composite back-to-front; old firmware
  falls back to flattened layer. Minimal variant: one extra underlay
  idx/msk (complete body only) under current sprite. Inverse
  renderer (invL) alone fixes splat holes/speckle, NOT missing
  occluded pixels. Authoring can only pad/clip/align masks (v21).
- FLAG: right hip notch/growth + lean outline fragmentation remain
  (engine limit, evidence above); similarity unchanged ~7.12
  conditional judge FAIL; legacy face; device unverified; not pushed.
