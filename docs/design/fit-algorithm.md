# Character fit algorithm (static-first) — prototype 2026-12-24
Lin: 「eval做好了，下一步是做怎么fit character的算法，我感觉静态比较快，所以新的设计可以先看静态，过了再动态。静态记得考虑进去我们的系统preference，也就是小豆眼和手套是可以的」

## Pipeline
1. **Ref measurement (one ref, one basis).** Crop plain-bg official/Lin ref.
   Measure ratios on THAT image only: body w/h, ear/hair length+mid-width,
   tip/emblem fraction, cheek/feature Ø+inset, eye span+height fraction,
   tail/appendage diagonal+broadness, width profile (25/50/75% body height),
   foot stance, glove height. Mixed-ref targets caused v1 false pass.
2. **Parameterised native renderer.** Body = squat rounded-rect column +
   belly ellipse (vertical sides, not egg taper); thick constant-width ears;
   diagonal lightning tail polygon; face/gloves/feet paint. Params ~30,
   ranges bounded by template/stage (floor 152, stage 256×160).
   **System preferences exempt from penalty:** bean-eye SIZE, glove mitten
   shape (vs arms), system w-mouth shape. Still scored: eye span/position,
   glove presence+outline+height, mouth position.
3. **4 seeds** spanning templates (lfF pear / wide-head / Mapupu-ish /
   pixel-proportion; v2: squat / wider / taller / big-tail).
4. **Static search (fast, ~17–21 s for 6–7 rounds × 48–56 pop):**
   evolutionary mutation, keep top-4, breed top-8, shrinking step.
   Static = 0.5·code + 0.5·feature − penalties.
   - code = similarity_score: IoU 0.5 + palette 0.3 + aspect 0.2 (×10)
   - feature = 10·exp(−3.5·mean weighted ratio error vs ref targets)
   - penalties: disconnected appendage, enclosed holes (census-pocket
     proxy), stage overflow.
5. **Blind LLM judge gate (mandatory).** Code+feature alone overrates:
   v1 static 7.80 but blind judge 5.7–5.9. Final static per eval system
   = 0.5·(code+feature) + 0.5·judge; feature <6 = identity reject.
   Judge defects must be converted to measurable features before re-search
   (v2 added width-profile, ear mid-width, cheek inset, eye-y fraction,
   tail broadness, foot stance).
6. **Dynamic only after static ≥7.5 final.** Census interior=0 (hard),
   flicker ≤1.25×Ana, dynamic_score ≥6, sampled-frame zoom inspection
   (appendage roots, glove lines). Overall = min(static, dynamic).

## Cheeked mascot test evidence
- v1 (fit.py, mixed-ref targets): seeds 5.83–6.65 → search 7.80
  (IoU 0.737, feature 8.04). Blind judge 5.7–5.9 → final ≈6.8, reject/
  conditional. Defects: narrow column body, thin ears, small black tips,
  rectangular tail, cheeks outside silhouette, blank forehead.
- v2 (fit2.py, structural body + defect features): seeds 6.43–7.40 →
  search 7.91 (cand0) / cand1 IoU 0.809 static 7.90.
- Dynamic cand0/cand1: dynamic_score 9.86/9.35 pass BUT census
  interior 233/278 FAIL (tail–body pocket in warp). Dynamic_score alone
  is not a gate; census is hard. Next fit iteration must add warp-proxy
  to static objective: tail–body channel width, skeleton-band match,
  mask-class geometry (lfF kept channel via tail_dx −17).

## Flags / limits
- Static search optimises the objective it is given; wrong targets or
  missing structural features → confident false pass. Judge gate +
  defect-to-feature conversion is part of the algorithm, not optional.
- Palette caps code ≈7.5–8.0 (flat pixel vs ref shading); IoU bbox
  normalisation hides absolute stage occupancy.
- Renderer is cheeked-mascot-shaped (ears/tail/cheeks); generalising needs
  per-character feature primitives (hair, hood, emblem, outfit) with
  same search/scoring shell. Fresh-character test not done this round.
- No push, device unverified, legacy face (no voice stamp).

## v2 blind judge
cand1 6.9 > cand2=cand3 6.6 > cand0 6.5 (bean eyes/gloves/w-mouth exempt).
Final static cand1 = 0.5*7.90 + 0.5*6.9 = 7.40 conditional, below 7.5 gate.
Remaining: body too rectangular, ears short/blunt, tail narrow, blank
forehead, feet merge. Next features: corner roundness/trapezoid taper,
ear tip pointedness+splay, tail upper-segment width, eye-cheek gap.

## v3 iteration (Lin: iterate to pass or 50+ no converge)
64 search generations (8 runs x 8) + ~25 dynamic sweeps.
Trajectory: static 6.03 (tail polygon broken) -> 7.66 (segment tail, bat)
-> 7.76 flat blade, judge 7.2 final 7.48, census 225 glove arm
-> census 0 glove body but lean glove speckle tear, judge FAIL
-> 7.93 IoU 0.83 (ellipse head/belly, tail overlap body census 0,
   glove rigid appendage bone parent chest gain 0.3), dynamic_score 9.66,
   census MAX interior=0. Blind judge still FAIL (likeness/animation).
Best cand0 static code+feature 7.93, census 0, dynamic 9.66.
Remaining: head cat-like flat crown V ears, tail blade small vs ref,
gloves cream circles, feet nubs, lean speckle. Not converged to judge PASS.

## v4 + governance
See ITERATION_FRAMEWORK.md. Eval frozen without Lin approval; iteration
framework versioned in versions/, revertable; 20-round efficiency review.
v4 static 7.92, census0 only tail gain0.0, judge pending.
