# Avatar Generation + Detection System

Repeatable system distilled from Bangboo (smooth) → cheeked mascot (exposed
every limit) → eval v3 → fit v1–v24 → multi-layer engine. Lin approved
Cheeked-mascot v24 round head 2026-12-26 (「这个可以了」) and asked to
summarize the journey into a reusable skill/system.

Companions: `character_creation` skill (Rig2 phases, templates, face
profiles, firmware card) and `avatar_eval` skill (standalone
detection/bench, split out 2026-12-27). This skill is generation;
eval detail lives in `avatar_eval`, not here. Read all three
before a new avatar.

Canonical sources (read originals before reusing numbers):
- Eval: `tools/avatar-eval/` README +
  similarity_score.py + dynamic_score.py
- Fit: `docs/design/` ALGORITHM.md,
  ITERATION_FRAMEWORK.md, OSS_RESEARCH.md, versions/fit_vN.py,
  v22/v23/v24 params json
- Multi-layer: `docs/design/multilayer-character.md`,
  layers.py; sample `(local sample, not in repo)/`
  EVALUATION.md + sample/ (3-record cheeked mascot)

## 0. Governance (Lin, non-negotiable)

- **Eval framework changes need Lin's agreement.** Iteration framework
  (renderer primitives, search, objective proxies) Muse may
  self-propose/self-change, but versioned + revertible
  (`versions/fit_vN.py`, revert = copy back).
- **Every 20 rounds**: iteration-efficiency review (score gain/round,
  census0 feasible rate, judge delta, wall time); update framework if
  plateaued. Record in ITERATION_FRAMEWORK.md.
- **Only Lin accepts deviations.** Reviewer/judge may flag, never
  accept. Every delivery carries flagged deviations in same message.
  Scores are a filter, Lin's eye/labels win. Never call a character
  passing/ready/more alike while withholding flags.
- Approval scoped to what Lin validated (「我只验证了ana，其他角色一个
  一个来」). One character at a time. Terse "Ok" beside questions ≠
  build/publish go. No publish/push/token without explicit go.
- Any system/engine update must not break old logic: old characters
  regression byte-identical / census0, old firmware fallback.

## 1. Brief + reference (measured, not adjectives)

1. Name (Lin's exact label), concept, signature features that must
   survive at stage scale, simplifiable features.
2. **Real reference art, always.** Tuning against a self-drawn
   schematic produced an unlike cheeked mascot a reviewer wrongly passed
   (2026-12-19). If character has own chibi/ED form, THAT is the
   reference, not general official art. Prefer clean-background
   official art; photo refs make palette/aspect unreliable, IoU
   inflated — weight feature+judge, flag it.
   **Reference form close to device capability (Lin, 2026-12-27:
   「reference图可以尽量找本身就和我们device capability接近的。
   比如pixel，Q版，3Ds，idle，gameboy相关的」).** Search order:
   (1) character's own chibi/Q版 / ED form; (2) pixel-art sprite
   (Game Boy / GBA / DS / 3DS-era sprite, Pokémon-style front
   sprite); (3) idle-game / chibi mobile-game form; (4) flat
   sticker / emoji / plush form; (5) only then general official /
   Sugimori / realistic art. Measure proportions from the chosen
   device-close form, NOT from realistic/full art — its head/body
   ratio, limb length, eye size and detail density are already
   solved for a small low-res screen, which is our constraint.
   Record in brief: reference form, source, why chosen, and any
   deviation the form itself introduces vs canonical design.
   Charmander lesson (2026-12-27): measured from Sugimori official
   art → egg head, narrow belly, thin U tail, similarity 6.38;
   a pixel/chibi/idle Charmander reference should have been the
   basis. Rerun candidate with device-close reference.
3. **Multi-keyword reference pull (Lin, 2026-12-27: 「每次我们可以
   从不同keyword pull多张当reference」).** For every character,
   pull multiple references with different keywords — `<name> pixel
   sprite`, `<name> chibi Q版`, `<name> 3DS`, `<name> idle game`,
   `<name> Game Boy sprite`, `<name> plush sticker` — and build a
   reference sheet (labelled by keyword/form/source). Compare forms
   side by side before choosing; different keywords surface
   different solved proportions (pixel = silhouette, chibi = head
   ratio, idle = idle pose/flame, plush = simplified features).
   Then pick ONE primary measurement basis from the sheet (next
   rule); other refs are sanity/feature checks, not mixed ratios.

3b. **Reference quality gate (Lin, 2026-12-27: 「有些图不适合做reference」).**
   Score every pulled reference BEFORE generation, 0/1/2 each:
   device-close form .18, front-facing .16, full-body .12, face
   visible .12, clean background .10, silhouette clear .12,
   resolution .06, occlusion-free .08, palette simple .06
   (weighted /2*10). >=8 primary measurement basis; 6.5-8
   secondary/sanity only; <6.5 reject. Hard rejects: side/back
   view for front avatar, head-only icon for full body, occluded
   signature feature, clutter photo background, watermark over
   face. Log every pulled reference incl. rejected (features,
   rubric, chosen?, eval, Lin choice). **OPD distill (Lin,
   2026-12-27: 「可以直接opd distill」):** do not wait for historical
   labels — sample references on-policy (all 6 keyword forms incl.
   rubric rejects), teacher = FIXED-budget generation (1 first-draft
   candidate/ref, frozen renderer/eval/judge versions, bean+gloves)
   + avatar_eval similarity vs its own reference; student predicts
   teacher similarity from reference alone (rubric features + image
   stats, numpy ridge). Fixed budget is mandatory: same ref scored
   7.22-8.74 across iterations. Pilot 10 chars x 6 refs = 60 labels,
   target 90; every real character contributes 6 labels. Student
   shadow-scores until LOCO corr beats rubric 0.72; rubric gate
   stays authoritative until then. Design:
   (local reference-quality workspace, not in repo)/OPD_DISTILL.md
   **Ranking scope (Lin, 2026-12-27: 「暂时先到能做ranking就行，
   比如搜索100张图片选出前4。而且这4张还得不一样」):** current
   goal is RANKING, not absolute score calibration. Pull ~100 refs
   across keywords, score all (rubric-proxy from image stats +
   description text blended with ridge student shadow), dedupe
   near-duplicates (perceptual hash), select top4 by MMR
   (quality vs diversity over form/aspect/fg/palette) with max 1
   per form — top4 must differ in form/face/proportions, they seed
   the 4 first drafts. Pipeline:
   (local reference-quality workspace, not in repo)/rank_refs.py

4. **One reference = one measurement basis.** Mixing references
   inflated fit v1. Measure ratios on that image only: body w/h +
   width profile (25/50/75% height), head/hood w, ear/hair length +
   mid-width + tip fraction, cheek/feature Ø + inset, eye span +
   height fraction, tail/appendage diagonal length/width/steps,
   foot stance/spacing, glove height, emblem size/position.
5. Deviation register before drawing: deliberate departures + reason.
   Unflagged deviation invalidates a PASS.

## 2. Template / frame first

Templates (`character_creation/references/templates.md`): T1 Ana Bear
(cute animal/mascot first), T2 Human/Little Girl, T2b boy, T3 Chubby
Mapupu (wide/hooded, pear body), T3b Sketchy. Standard frames:
Chubby Mapupu vs Little Girl/Ana Bear — inherit proportions,
skeleton, landmarks, pivots, nubs, skin bands; change palette,
ears/hair, face, outfit, badge, prop. Wrong frame = likeness fail
(Mapupu-body cheeked mascot read as Mapupu in cheeked mascot colours, rejected).
Custom frame only with recorded reason + Lin approval. Face forward,
close to existing rig, dance moves unchanged.

**System preferences — DEFAULT, no per-character direction needed**
(Lin 2026-12-27 「我不是说了默认可以用豆豆眼和手套么」, after
Charmander wrongly kept orange arms+white claws): bean/dot eyes
8×9 (「小豆眼」) AND cream gloves are the default for every new
avatar, exempt from likeness penalty. Character-native hands/claws/
paws are replaced by system gloves (short stub or gloves-only no
arms directly on body) unless Lin grants an exception or identity
destruction is flagged AND Lin approves keeping native hands —
builder may not silently keep claws/arms as a "deviation".
Exceptions on record: Ellen sleepy flat_deadpan eyes, 橘福福 mouth.
Glove reads distinct overlapping body (2px outline, front layer).
System mouth / w-mouth shape default likewise. Still scored: eye
span/position, glove outline/height/presence, mouth position.

Face profiles opt-in per character, never inferred: legacy / arc /
squint_b2 / flat_deadpan / ring (Bangboo, no mouth any state) /
eyes_only. Declare only after five-state validation
(rest/listening/thinking/speaking/error, census0, rest
byte-identical); mouth stamp on baked mouth; eye colour sampled
from baked eye. Expressions anchor on original face, small deltas.

## 3. Generation: parameterized native fit, static-first

Lin: 「静态比较快，先看静态，过了再动态。静态考虑系统 preference，
小豆眼和手套是可以的。」 Native geometry, not pixel sticker
(bitmap foot lift drags body outline).

1. Parameterized native renderer (~30 params, bounded by
   template/stage 256×160, floor y≈152): body width-profile/dome,
   ears/hair, tail/appendage polygon, face, gloves, feet. Primitives
   must be able to express the character — optimizer cannot invent
   primitives it cannot express (ellipse-union = flat-crown cat head;
   3-rectangle tail = slab without lightning steps).
2. **4-variant exploration each round** (Lin 2026-12-20): variants
   spanning design axes (proportions/face/ears/accessory), fresh
   reviewer subagents score all numerically, breed next round from
   winner(s) keeping diversity (crossover/niching, Pareto NSGA-II
   style; single-objective elite search = premature convergence).
   **First draft = 4 variants for the USER to choose (Lin,
   2026-12-27: 「初稿也可以给用户四种来选」)** — not only internal
   reviewer breeding. Present 4 distinct first-draft directions
   (e.g. pixel-proportion / chibi-round / idle-pose / compact)
   side by side on white with reference sheet + per-variant eval
   scores, let user pick direction, then iterate/breed the chosen
   one. Reviewer scores inform, user choice decides direction.
   **4 first drafts MUST come from 4 DIFFERENT references (Lin,
   2026-12-27: 「怎么感觉脸都长一样，应该四个设计来自四种不同的
   reference」).** Each variant is derived from its own reference
   form (e.g. pixel/GameBoy, chibi Q版, 3DS/idle, plush/sticker) —
   face/head/mouth/eye placement/proportions follow THAT reference,
   not one template face re-proportioned 4 ways. Bean eyes + gloves
   stay system default, but eye span/height, mouth shape/size,
   muzzle/cheek/blush, jaw/chin, head w/h must visibly differ per
   reference. Face-diversity check before presenting: face-zoom sheet
   side by side; if faces read identical at zoom, redo — parameter
   tweaks on a shared face do not count as 4 designs. Label each
   design with its reference keyword/form + the face traits taken.
3. Static search: score = 0.5·code + 0.5·feature − penalties.
   code = IoU/palette/aspect; feature = weighted ratio error vs
   measured reference; penalties: detached components, enclosed
   pockets, stage overflow.
4. **Blind judge is a hard gate**: final similarity =
   0.5·(code+feature) + 0.5·judge. Code-only and LLM-only both
   overestimate (v1 code+feature 7.80, judge 5.7–5.9). Judge defects
   must become measurable features before re-search, else optimizer
   games the proxy (crown_hw in ratios but never rendered).
   Single-judge variance is large (7.7 vs 5.6 same family) — rerun
   judge on finalists; a stale judge score invalidates candidate
   status (v14 7.52* → rerun 6.9 → conditional).
5. Dynamic only after static passes (see §4), but dynamic-in-loop:
   census-check diverse elites during search, bone gain/pivot in
   search params, census penalty inherited by children — static
   optimum otherwise lands in census-infeasible region.

Iteration: ordinary new character iterate until reviewer converges
PASS, **max 5 rounds**, then escalate with remaining defects + best
candidate. Fit-framework deep work: Lin may direct longer
(cheeked mascot: pass or 50+ no-converge). Version every framework change.

OSS candidates researched, none adopted yet (OSS_RESEARCH.md):
pycma (CMA-ES) + pymoo (NSGA-II) immediate, VTracer + distance
transform for contour/chamfer loss, JAX soft-splat differentiable
warp medium spike. Excluded: Spine/Live2D licences vs Apache-2.0,
Animated Drawings, CLIPasso non-commercial, DEAP stagnant. Adoption
needs matched-budget A/B + census across Pareto front.

## 4. Detection: avatar_eval skill (standalone)

Detection is owned by `skill/avatar_eval/`
(SKILL.md + references/bench-protocol.md), split out 2026-12-27
so eval benches independently. Summary only here — read that
skill before scoring; do not re-derive thresholds from memory.

- Eval v3: **overall = min(similarity, completeness)**; candidate
  similarity ≥7.5 AND completeness ≥6; either <6 or feature <6
  = reject; similarity 6.0–7.5 conditional with flags.
- Similarity = code (IoU/palette/aspect) + measured feature
  checklist + blind judge 50/50; bean eyes/gloves exempt,
  placement scored. Completeness = dynamic full-image (speckle,
  detached, glove outline, armpit, signature persistence, notch,
  holes). Hard gates census interior=0, flicker ≤1.25× Ana.
- Sampled-frame + zoomed-junction inspection mandatory, re-sample
  all after FAIL, white-bg checks exact-colour conversion only.
- **Eval changes need Lin's agreement** and a labelled-set bench
  (fix12/lfF/mpB/dtA/Bangboo/cheeked-mascot v24) with confusion vs
  Lin labels before adoption. Generation optimizes against the
  frozen eval; never edit eval to make a candidate pass.
- Rigid-bone budget `RIG_RIGID_MAX=4` (generation-side constraint
  eval catches as lean gaps): exceeding silently truncates later
  bones. Count rigid bones; prefer merged/pair bones consciously.

## 5. Layer rules (authoring, Lin-directed)

Author layered, each part complete shape, own silhouette outline:

- **Body in front, covers tail overlap; body outline separates
  tail from body**, preserved side-on/leaning
  (「尾巴和身体之间应该有身体轮廓线分离」「侧身保留身体轮廓线」).
  Tail excluded from body union so separation line survives.
- **Gloves in front of cheek blush** (cheek first, glove last).
- **Ear–head: no border.** Ear∪head union outer outline only; no
  internal line where ear meets head. **Ears attach directly, no
  flare/diffusion smoothing** — widened ear roots (ear_flare 11)
  distorted head shape; roundness comes from head profile itself
  (v24: ear_flare 0, round dome profile_pts, continuous arc).
- **Head round**: smooth dome, no flat crown / V notch / temple
  shoulder step; reference head curvature measured.
- **Tail brown root**: small diagonal wedge intersected with tail
  shape (cannot exceed tail silhouette), mostly tucked behind
  body/glove, outline only on cut edge — not rectangular tag,
  not full ring outline.
- **Outlines unified ~2px at all angles** (Euclidean EDT, not
  Chebyshev: diagonal 2.8px vs vertical 2px read uncoordinated
  「有的粗有的细」). Cheek/glove/thumb/foot/root rings 2px;
  separation band total 2px, not stacked 5px.
- Complete shapes under occluders: complete body under glove
  (armpit), complete cheek under glove, complete ear at root,
  body contour under tail. No pads/sep-band hacks once multi-layer.

## 6. Multi-layer engine + export

Root cause multi-layer solves: authoring layered but export
flattened to one rest_idx + rest_msk; occluded pixels don't exist;
bones move parts apart → air gaps; adjacent different-bone pixels
squeeze → growths; forward-splat holes + majority gapfill →
speckle, eaten outlines. Inverse renderer alone cannot fix missing
occluded pixels — separate problems, separate fixes.

- **Flexible framework** (Lin): author chooses layer count 1..12,
  per-layer bone (root/pelvis/chest/head/arm/foot/skin-bands/
  rigid 16+k), per-layer z −4..4. Not fixed 3–4 layers.
- **cheeked mascot = 3 records**: tail (z−1, rigid tail) / body incl.
  ears+cheeks+face+feet baked (z0, skin) / hands merged (z+1,
  chest). Tradeoffs flagged: merged hands can't wave independently,
  baked ears lose rigid sway, baked feet lose lift. 4-record
  (split hands) / 9-layer remain available same format.
- Wire: skippable TLV `0x8006` LAYERS v1, complete-shape layers
  (idx+msk+bone+z, own outline). **Flattened sections mandatory
  and byte-identical to no-layers export** → old firmware skips
  TLV, renders today's figure; removing 0x8006 yields no-layers
  file byte-for-byte in body. Bad LAYERS ignored whole → flattened
  fallback, never rejects character. Rest composite diff 0px.
- Render: back-to-front inverse warp per layer, composite;
  face overlays/props/floor/cycle unchanged; no-layers characters
  untouched legacy path. Census layered cheeked mascot 0/141 poses
  (legacy flattened 52).
- `.mchar` must include animation cycle (device rejects
  `--no-cycle`); export cycle palette+sections, validate with
  device parser before push. Distinct versioned names, size/hash,
  diff-only verification (pixel diff confined to intended region).
- Publish path is gadget-chat ownership: design doc sync, OTA/OOM
  publish gate fail-closed, beta first, unconfirmed-chain cap,
  no publish without Lin go. Character push needs Lin direction;
  re-check live config before push.

## 7. Reviewer loop + delivery

Fresh-context reviewer (never builder), given brief + reference +
GIF + gate numbers, not builder conclusions. Checklist: silhouette/
gaps worst frames, face zoom, expression overlays one-mouth, prop
grip/floor, feet visible alternating lift, detail warp, loop seam,
light-background readability, **source-likeness scorecard feature by
feature vs reference side-by-side** (match/minor/deviation), gate
numbers sane. PASS only if animation AND likeness both pass.
Builder fixes → new versioned GIF → gates re-run → reviewer
re-checks full checklist. 4 variants scored each round (§3).

Delivery to Lin: animated GIF (not only contact sheet), white-bg
rest/lean, reference vs before vs after side-by-side, zoomed
junction crops, scores similarity×completeness, census/flicker,
flagged deviations + tradeoffs, device-unverified stated plainly.
Explanations detailed, newcomer-readable, Lin's language
(「以后都要给我解释清楚」); status spare, why full.

## 8. Failure lessons (do not repeat)

1. Schematic likeness: self-drawn reference + reviewer PASS ≠ alike.
2. Proxy gaming: objective missing judge defects → confident false
   pass; unused params in ratios.
3. Primitive insufficiency: search can't fix unexpressible shapes.
4. Flattening occluded pixels: gaps/growths are export problem,
   not authoring; pads/sep bands distort rest pose.
5. Forward-splat + gapfill: speckle, fragmented fine outlines in
   extreme lean; outline-aware/inverse rendering separate fix.
6. Rigid bone cap silent truncation; count bones.
7. White-conversion threshold eats near-black signature pixels.
8. Stale judge/binary/filename false passes; fresh compile,
   versioned names, verify from delivered file.
9. Census ≠ sufficient: open gaps, detached large parts, style
   defects invisible to census; full-image + eye decide.
10. Undisclosed platform limits: state material limitations
    (input/text/sprites/clock/storage/network, layer/bone caps)
    before Lin chooses architecture, not after.
11. Bangboo smooth because round body/short ears/scarf/round
    gloves/no long tail — none of weak points. Long ears/tail,
    diagonal outlines, occluding gloves expose every limit;
    test those first.

## Contour-traced authoring (proposal, Charmander C3 2026-12-27)
When clean device-close reference exists, prefer contour-traced layered sprite over parametric primitives: segment, split tail/body/hands, complete occluded shapes, quantize, stamp bean+gloves, multi-layer warp. Parametric manifold cannot express asymmetric organic contours. VTracer = contour cleanup. Pixel capture only pixel refs. Public repo: no copyrighted ref art, user-supplied/licensed only.

## Contour route rules (Lin 2026-12-27)
Contour-traced with reference arms kept: NO gloves overlay. Gloves default only parametric/no-arms designs. Tail layer root wedge complete under body (clipped to body mask) so lean shows no white gap. Eyes stamped at reference eye centroids, not template positions.

## Completeness auto-fix loop (Lin standing rule, 2026-12-27)
「animation completeness应该是自动检测自动解决的。以后我再发现有问题的都需要反馈系统修复eval」
Generation does not hand Lin completeness defects to spot. Loop:
detect (census/detached/junction gap/lean contact/landmark delta/
arm-glove duplication/speckle/flicker, all poses full-image) →
auto-fix from catalogue (root wedge deepen, rigid gain/pivot,
dilate+re-outline, landmark reposition to reference centroid,
remove gloves when arms kept, complete under-layer, union outline)
→ full re-eval → repeat until completeness≥6 + census0 +
detached0 + no junction gap, max 5 rounds then escalate with tried
fixes. Any Lin-found defect becomes bench negative + detector +
autofix rule in avatar_eval before next delivery. Detail:
avatar_eval SKILL.md "Completeness auto-detect + auto-fix loop".
