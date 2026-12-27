# Pixel character auto-fix pipeline — prototype research (2026-12-22)

No push/publish. Prototype: `autofix_detect.py` in this directory.

## What was tested on cheeked-mascot data, no human labels

### 1. Static mask-leak detector — WORKS, clean signal
ARM mask pixels with torso-skin role (idx 9) = leak; glove cream (idx 10) expected.
- Old rect mask (pixa_body): ARM 828px, torso-skin inside ARM 260px, leak_frac 0.314
- Fixed mask (pixafix): ARM 247px, torso-skin 4px, leak_frac 0.016
Threshold leak_frac >0.05 flags the exact defect Lin caught ("身体一部分也动了").
Auto segmentation that produced the fix is already colour-component based:
cream connected components = [123, 120, 4, 4, 4] — two gloves are unambiguous
largest components. Generalises: appendage class = distinct colour role +
connected component + position prior; never rectangle masks.

### 2. Detached-component per frame — FAILS on tail root
fix6 lean frames: foreground is ONE component (4- and 8-connectivity),
erosion 1–2px still one component. The brown root triangle visually detached
is pixel-connected via thin yellow/outline bridge. Naive component counting
cannot catch junction defects. Needs colour-aware junction check: track the
brown root component's distance/overlap to tail blade + body across frames,
or neck-width profile along appendage skeleton. Not yet prototyped to PASS.

### 3. Enclosed-slit detector — flags lean, too many false positives
Elongated enclosed bg holes: fix6 ranges 128–160, 164–192, 200–221,
228–242 (269-frame GIF; lean ≈128–192 maps to known f144–192 defect window).
But fix7 (root fixed) flags identical ranges — normal arm/body/tail
negative space also encloses. Useful as "zoom here" pointer for reviewer,
not as gate.

### 4. Speckle — ubiquitous, needs baseline
Tiny isolated components in all 269 frames both versions. Absolute count
useless; delta vs rest frame / per-character baseline could work.

### 5. Frozen runs — GIF retiming hides it
Delivered GIFs are retimed (269 frames, 80ms), identical-frame runs vanish.
Pacing detection must run on raw engine frames, not delivered GIF.

## Auto-fix design (validated pieces marked)
1. **Auto mask segmentation** [validated on gloves]: quantize → colour-role
   connected components → class by role+position+size; leak_frac gate per class.
2. **Junction filler** [manual version validated]: underlay discs behind
   appendages (body colour) so vacated area never holes; filler tab at
   tail/hip junction. Automate: dilate appendage base into body, assign BODY.
3. **Sampled-frame defect pointers** [partial]: slit+speckle-delta+detached
   produce zoom-crop candidates; fresh reviewer confirms. Tail-root class
   defect still needs colour-component tracking (next prototype).
4. **Face stamp for pixel chars**: skip stamp / legacy profile, or align
   stamp to detected pixel eyes (dark components in head region). Cheeked mascot
   scribble came from stamp over baked eyes — default pixel = no stamp.
5. **Pivot suggestion**: appendage component base centroid (component ∩
   body dilation ring) as rigid pivot; ear bbox/component split L/R by x.

## Few-shot readiness
Not yet. Mask segmentation + leak gate are few-shot ready. Junction
detection is the blocker: the defect Lin catches most (root/junction)
is exactly what naive detectors miss. Next: colour-component junction
tracker prototype, validate on fix6 (must flag lean) vs fix7
(must pass), then bake into skill as mandatory gate.
