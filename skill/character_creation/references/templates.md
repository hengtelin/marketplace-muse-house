# Character templates — try these first (Lin, 2026-12-19)

Rule: **every new character starts by trying the proven templates
below — Ana Bear first for cute animal/mascot sources — before any
bespoke body.** Render quick rest-pose candidates on the 2 most
plausible templates (palette/ears/hair/face/outfit only, skeleton
untouched), compare against the reference side by side, pick the
winner, then refine. A custom body is a flagged deviation needing
Lin's approval, with the template-try evidence attached showing why
no template fits. Thin/long bespoke arms are a known failure (Eous
B, 2026-12-19): use the template's short arms.

Visual sheet: `template-sheet.png` (this folder; also
`skill/character_creation/references/template-sheet.png`).
Stage 256×160, floor y=152 for all.

## The templates

Only **two skeletons** are proven; the rest are art-style/outfit
variants on them. Do not invent a third skeleton casually.

### T1 — Ana Bear (default first try: cute animal / mascot / animal-girl)
- Files: `rig-generic/make_ana.py`, `char_ana.c`,
  `chars/ana/{rest_shape.h,landmarks.json,rest_preview.png}`;
  demo `previews_ana_v4.gif`. Built-in card 3.
- Skeleton (shared with T2): bbox x92–164, y34–154 (72×120);
  eyes (118.5,81.5)/(137.5,81.5), mouth (128,91.5),
  shoulders (104,106)/(152,106), **short-arm nubs (99,113)/(157,113)**,
  pelvis/chest/neck pivots y118/106/97, skin bands
  92/100/112/124/130/146, `big_happy_eyes=1`.
- Silhouette: big round head + round ears, A-line dress/body,
  stubby paws at hip height, short legs/feet. Reads cute at 320×240.
- Try first for: Bangboo-like mascots, animal ears/tail characters,
  plush/toy sources, any "不够可爱" redo. Change ears, hair, face,
  outfit, palette, prop only.
- Watch: A-line hem can fight sources with a distinct waist/hips or
  a big chest emblem/scarf — solve with outfit drawing inside the
  silhouette, not by narrowing the body. Zhao used this frame;
  skirt colour/shape deviations came from drawing, not the frame.

### T2 — Human / Little Girl (human sources)
- Files: `make_girl.py`, `char_girl.c`, `chars/girl/…`;
  demo `previews_girl_v14.gif`. Built-in card 2. Lin: may be called
  the **Human frame** (2026-12-16).
- Same skeleton/landmarks/nubs as T1 (identical numbers above);
  difference is art: human face, hair mass, dress, bare legs/shoes.
- Try first for: human girls/women, uniform/plugsuit/sport kit —
  Rei and Sakuragi both used it. Chibi ~1.8 heads is inherent;
  record as deviation vs tall sources, don't stretch the frame.

### T2b — Human boy / outfit variant (Huger example)
- Files: `make_tiger.py`, `char_tiger.c`, `chars/tiger/…`
  (landmarks.json records `"frame": "Human (Little Girl / Ana Bear)"`,
  same pivots/nubs/skin bands; bbox x92–187 incl. tail).
- Same T2 skeleton with cap/jacket/jeans/sneakers + animal head —
  proof the Human frame takes boy/outfit/animal-head variants
  without skeleton changes. Start male/outfit characters here
  (Sakuragi-style) instead of redrawing a body.

### T3 — Chubby Mapupu (wide pear / hood / onesie)
- Files: `char_mapupu.c`, `chars/mapupu/rest_shape.h`
  (69×110 at offset 94,43.5; no landmarks.json — numbers live in
  `char_mapupu.c`); demo `previews_mapupu_generic_v2.gif`.
  Built-in card 1 (Rig2 Chubby; card 0 is the separate SDF Mapupu).
- Skeleton: eyes (118.5,89)/(136.5,89), mouth/grin (128,95.5),
  **nubs (96.3,107.5)/(159.3,107.5)**, `big_happy_eyes=0`
  (classic 4×2 happy stamp), skin bands per Sketchy reuse
  90/102/110/122/122/146.
- Silhouette: wide chubby pear body, tall hood/ears, face window,
  side nub arms, no leg split. Try first for: hooded/onesie
  mascots, wide round sources, characters that are "X drawn in
  another style" (Sketchy lesson). Eous first attempts used T3;
  if arms read thin/long, switch the try to T1/T2 short arms
  rather than hand-drawing arms on T3.

### T3b — Sketchy style (art style on T3, not a skeleton)
- Files: `make_sketchy.py`, `char_sketchy.c`, `chars/sketchy/…`;
  demo `previews_sketchy_v29.gif`. Built-in card 4.
- T3 proportions/pivots/nubs/skin bands; one pale fill, blue marker
  outline, baked grin, mouth stamp parked on forehead (128,63).
- Use as the starting point for outline/marker/white-fill styles —
  and heed its lesson: ≥3 px silhouette ring and/or tint fill,
  verified in motion, or the outline breaks up.

## Not templates (do not start from these)
- **Totoro / cheeked mascot** (`char_totoro.c`, bespoke cheeked-mascot body): bespoke
  wide bodies (nub spans 76–180 / 78–174), Totoro unapproved with
  flagged deviations, cheeked mascot abandoned by Lin. Reference only for
  very wide sources; using one is a custom-frame deviation.
- **SDF Mapupu** (card 0): separate renderer, talks/gaze; not a
  Rig2 capture template.

## Template-try procedure (phase 1–2)
1. Measure source proportions (skill phase 1). Shortlist by shape:
   cute animal/mascot → T1 first, T3 second; human → T2/T2b;
   wide/hooded → T3 first, T1 second; marker/outline → T3b style
   on the winning skeleton.
2. Quick rest candidates on the top 2 templates: inherit skeleton,
   landmarks, nubs, skin bands, mask structure unchanged; change
   only palette, ears/hair, face, outfit, badge, prop. Keep arms
   the template's short arms — never thin bespoke arms.
3. Side-by-side vs reference (same scale/orientation) + measured
   ratios; pick winner or flag why both fail. Only then refine,
   run gates, reviewer loop as usual.
4. Record in the brief: templates tried, winner, what was changed
   vs inherited, deviations. Reviewer judges the template choice
   in the likeness scorecard.
