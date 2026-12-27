#!/usr/bin/env python3
"""Completeness / dynamic (sampled-frame) dimension -- EVAL v3.

Eval v2 (Lin approved 2026-12-24 18:35 PST 「改」): eval split into
SIMILARITY (static, similarity_score.py) vs COMPLETENESS (dynamic,
this file: warp cleanliness + junction integrity incl. armpit gap).
overall = min(similarity, completeness). Candidate: similarity>=7.5
AND completeness>=6 (feature gate <6 still reject). Snapshots in
versions/dynamic_score_eval_v{1,2}.py.

Eval v3 (Lin approved 2026-12-24 19:12 PST 「同意」, proposal
docs/design/EVAL_PROPOSAL_FULLIMAGE.md):
full-image completeness additions, whole sampled frame, no named spots
(Lin 18:54: ear black tips vanished + ear-root gaps, 「这些应该全图检测」):
- signature persistence: per-character declared signature colours with
  occlusion floors; sig_pen = min(4, sum max(0, floor-lean_min_ratio)*10).
  Declared colour absent at rest (<20px) = unmeasured, flagged, pen 0
  (undeclared feature = unmeasured blind spot).
- large detached: det_pen = min(4, max(0, detached_excess-12)/100) where
  detached_excess = max detached px (>3px comps outside largest) minus
  rest-frame detached baseline. Baseline subtraction is a calibration
  correction to the proposal: Bangboo preview GIFs carry a detached
  BANGBOO label pill (~1000px at rest, both-axes-pass label); absolute
  detached would reject it. Excess still catches v13 ear 891px -> pen 4.
  Blind spot: a part already detached at rest is baselined away unless
  the overlay is declared; rest_detached is reported for inspection.
- notch growth: notch_pen = min(3, max(0, (lean_notch_mean-rest_notch)
  -160)/50), flanked bg runs <=12px H or V inside fg bbox.
- holes: hole_pen = min(3, hole_max_px/25), enclosed bg components
  excluding floor-touching ones (body+floor-cut enclosure is an
  artifact, v14 magenta strip under body; excl. floor hole_max=3).
fg threshold >=5 from corner bg (iris black is only 16 from black bg;
>40 repeats the white-conversion bug class inside the checker).

Armpit gap (Lin 18:26-18:27: lean right armpit gap, must be in
dynamic check): background notch between glove and torso in lean.
Census misses it (open notch, not enclosed pocket). Metric: pale
glove cluster ROI (glove bbox inward 12 / down 20), bg scanline runs
flanked by fg both sides, run<=28px, below glove centre; lean window
max/mean. armpit_pen = min(4, max(0,lean_mean-8)*0.06 +
max(0,lean_max-35)*0.02). Calibrated: v12cand4 lean 91/59.1 -> pen
4.0 (completeness 10->6.0 borderline, gap flagged); v13 padlong
15/5.2 -> pen 0. No pale glove cluster -> armpit=null, pen 0, flag
N/A (yellow-mitten gloves are a blind spot, judge by sampled zoom).

Dynamic (sampled-frame) dimension for character similarity.

Lin labels 2026-12-24: fix12 static barely OK (glove outline unclear)
but lean/bend has sticker-warp problems; lfF/mpB/dtA dynamic OK but
ears/tail/head unlike (static fail). Static score alone cannot see this.

Metrics over sampled GIF frames (every 6th, resized 256x160):
- speckle: foreground pixels with <=2 fg neighbours (splat noise), avg/frame
- detached: small fg components (2-9 px) outside main body, avg/frame
  (tail-root/glove fragments, mask leaks)
- lean window (40-56% of cycle): same metrics in bend segment
- glove outline: if a pale-cream glove colour cluster exists, fraction of
  its boundary adjacent to dark outline vs same-hue body (low = glove
  melts into body, Lin's fix12 complaint)
- identity persistence: fg-area coefficient of variation across samples

completeness = max(0, 10 - speckle_pen - detached_pen - glove_pen
                   - armpit_pen - sig_pen - det_large_pen - notch_pen
                   - hole_pen)   # eval v3 full-image pens added
  speckle_pen  = min(3.5, max(0, speckle_avg-1)*0.30)
  detached_pen = min(3.0, detached_avg*0.50)
  glove_pen    = max(0, 0.5-outline_ratio)*2  (only if glove colour found)
Thresholds: >=6 dynamic pass, <6 dynamic fail. Overall candidate requires
static>=6 AND dynamic>=6; overall = min(static, dynamic).
"""
import json, sys
import numpy as np
from PIL import Image
from scipy import ndimage


def load_frames(path):
    im = Image.open(path)
    out = []
    for i in range(getattr(im, 'n_frames', 1)):
        im.seek(i)
        f = im.convert('RGB')
        if f.size != (256, 160):
            f = f.resize((256, 160), Image.NEAREST)
        out.append(np.asarray(f).astype(int))
    return out


def frame_metrics(f):
    fg = f.max(2) > 40
    fg[-12:, :] = False  # floor line
    lab, _ = ndimage.label(fg)
    sizes = np.bincount(lab.ravel())[1:]
    if len(sizes) == 0:
        return 0, 0, 0
    main_id = np.argmax(sizes) + 1
    main = lab == main_id
    neigh = ndimage.convolve(main.astype(int), np.ones((3, 3), int)) - main
    speckle = int((main & (neigh <= 2)).sum())
    # detached = small components OUTSIDE main bbox only; interior ones are
    # legit detail (Bangboo STAFF letters on black patch, stitch dashes).
    # fix12 lean fragments are exterior (4.98/frame), Bangboo 0.00.
    ys, xs = np.where(main); y0, y1, x0, x1 = ys.min(), ys.max(), xs.min(), xs.max()
    detached = 0
    for j, sz in enumerate(sizes, 1):
        if j == main_id or not (2 <= sz < 10):
            continue
        yy, xx = np.where(lab == j)
        if not (x0 <= xx.min() and xx.max() <= x1 and y0 <= yy.min() and yy.max() <= y1):
            detached += 1
    return speckle, detached, int(main.sum())


def glove_outline_ratio(frames):
    dark = yellow = cream_total = 0
    for f in frames[::24]:
        cream = (f[:, :, 0] > 240) & (f[:, :, 1] > 210) & (80 < f[:, :, 2]) & (f[:, :, 2] < 180)
        if cream.sum() < 20:
            continue
        cream_total += int(cream.sum())
        dil = ndimage.binary_dilation(cream) & ~cream
        dark += int((dil & (f.max(2) < 90)).sum())
        yellow += int((dil & (f[:, :, 0] > 200) & (f[:, :, 1] > 150) & (f[:, :, 2] < 80)).sum())
    if cream_total < 100 or dark + yellow == 0:
        return None
    return round(dark / (dark + yellow), 3)


def _glove_mask(f):
    r, g, b = f[:, :, 0], f[:, :, 1], f[:, :, 2]
    return (r > 210) & (g > 190) & (b > 70) & (b < 190) & ((r - b) > 60)

def armpit_frame(f):
    corner = f[0, 0]
    fg = np.abs(f - corner).max(2) > 40
    fg[-12:, :] = False
    gl = _glove_mask(f) & fg
    lab, n = ndimage.label(gl, np.ones((3, 3)))
    if n == 0:
        return None
    sizes = ndimage.sum(gl, lab, range(1, n + 1))
    comps = []
    for j in np.argsort(sizes)[::-1][:4]:
        if sizes[j] < 25:
            continue
        ys, xs = np.where(lab == j + 1)
        comps.append((xs.mean(), ys.min(), ys.max(), xs.min(), xs.max()))
    if not comps:
        return None
    ys, xs = np.where(fg); cx = (xs.min() + xs.max()) / 2
    flanked = np.zeros_like(fg)
    for y in range(fg.shape[0]):
        row = fg[y]; x = 0
        while x < len(row):
            if row[x]:
                x += 1; continue
            x0 = x
            while x < len(row) and not row[x]:
                x += 1
            if x0 > 0 and x < len(row) and (x - x0) <= 28:
                flanked[y, x0:x] = True
    out = {'L': 0, 'R': 0}
    for (mx, y0, y1, x0, x1) in comps:
        side = 'L' if mx < cx else 'R'
        ya, yb = int((y0 + y1) / 2), min(159, y1 + 20)
        xa, xb = (max(0, x0 - 12), min(255, x1 + 2)) if side == 'R' else (max(0, x0 - 2), min(255, x1 + 12))
        out[side] += int(flanked[ya:yb + 1, xa:xb + 1].sum())
    out['total'] = out['L'] + out['R']
    return out

def armpit_metrics(frames):
    n = len(frames)
    rows = [(i, armpit_frame(frames[i])) for i in range(0, n, 6)]
    rows = [(i, r) for i, r in rows if r is not None]
    if not rows:
        return None
    lean = [r for i, r in rows if 0.40 * n <= i <= 0.56 * n] or [r for _, r in rows]
    return {
        'lean_max': int(max(r['total'] for r in lean)),
        'lean_mean': round(float(np.mean([r['total'] for r in lean])), 1),
        'lean_L_max': int(max(r['L'] for r in lean)),
        'lean_R_max': int(max(r['R'] for r in lean)),
        'all_max': int(max(r['total'] for _, r in rows)),
    }



# --- Eval v3 full-image completeness -------------------------------------
# Signature presets: name -> (rgb, occlusion floor). Root-brown shade is
# per-design (fix12 131,97,24; lfF/mpB/dtA 123,72,24; fit v12-14
# 106,44,8) -- declare the design's actual shade in validate/caller.
SIGNATURE_PRESETS = {
    'cheeked': {'iris': ((16, 16, 8), 0.85), 'cheek': ((246, 40, 24), 0.85),
                'root': ((106, 44, 8), 0.45), 'glove': ((255, 230, 123), 0.85)},
    'bangboo': {'scarf_orange': ((246, 125, 24), 0.85),
                'ear_white': ((246, 242, 238), 0.85),
                'face_black': ((16, 16, 24), 0.85)},
}

def _flanked_notch(fg, max_run=12):
    out = np.zeros_like(fg)
    for axis in (0, 1):
        f = fg if axis == 1 else fg.T
        o = np.zeros_like(f)
        for y in range(f.shape[0]):
            row = f[y]; x = 0
            while x < len(row):
                if row[x]:
                    x += 1; continue
                x0 = x
                while x < len(row) and not row[x]:
                    x += 1
                if x0 > 0 and x < len(row) and (x - x0) <= max_run:
                    o[y, x0:x] = True
        out |= o if axis == 1 else o.T
    return out & ~fg

def _fullimage_frame(f, signature):
    fg = np.abs(f - f[0, 0]).max(2) >= 5
    fg[152:, :] = False  # floor line/shadow rows
    ys, xs = np.where(fg)
    bbox = np.zeros_like(fg)
    if len(xs):
        bbox[max(0, ys.min()-2):ys.max()+3, max(0, xs.min()-2):xs.max()+3] = True
    lab, n = ndimage.label(fg, np.ones((3, 3)))
    sizes = sorted(ndimage.sum(fg, lab, range(1, n+1)).astype(int),
                   reverse=True) if n else [0]
    detached = int(sum(s for s in sizes[1:] if s > 3))
    holes_m = ndimage.binary_fill_holes(fg) & ~fg & bbox
    hl, hn = ndimage.label(holes_m, np.ones((3, 3)))
    hole_max = 0
    for j in range(1, hn + 1):
        hy = np.where(hl == j)[0]
        if len(hy) and hy.max() < 150:  # excl. floor-touching artifact
            hole_max = max(hole_max, len(hy))
    notch = int((_flanked_notch(fg) & bbox).sum())
    sig = {}
    if signature:
        for name, (rgb, _floor) in signature.items():
            sig[name] = int((np.abs(f - np.array(rgb)).max(2) <= 12).sum())
    return {'detached_px': detached, 'hole_max': int(hole_max),
            'notch_px': notch, 'sig': sig}

def fullimage_metrics(frames, signature=None):
    n = len(frames)
    rows = [(i, _fullimage_frame(frames[i], signature))
            for i in range(0, n, 6)]
    rest = rows[0][1]
    lean = [r for i, r in rows if 0.40 * n <= i <= 0.56 * n] or [r for _, r in rows]
    lean_notch_mean = float(np.mean([r['notch_px'] for r in lean]))
    detached_max = max(r['detached_px'] for _, r in rows)
    detached_excess = max(0, detached_max - rest['detached_px'])
    hole_max = max(r['hole_max'] for _, r in rows)
    sig_out, sig_pen = None, 0.0
    if signature:
        sig_out = {}
        for name, (_rgb, floor) in signature.items():
            base = rest['sig'][name]
            if base < 20:
                sig_out[name] = {'rest_px': base, 'floor': floor,
                                 'lean_min_ratio': None,
                                 'unmeasured': True}
                continue
            lean_min = min(r['sig'][name] for r in lean) / base
            pen = max(0.0, floor - lean_min) * 10
            sig_pen += pen
            sig_out[name] = {'rest_px': base, 'floor': floor,
                             'lean_min_ratio': round(float(lean_min), 3),
                             'pen': round(pen, 2)}
        sig_pen = min(4.0, sig_pen)
    det_pen = min(4.0, max(0, detached_excess - 12) / 100)
    notch_pen = min(3.0, max(0.0, (lean_notch_mean - rest['notch_px'])
                             - 160) / 50)
    hole_pen = min(3.0, hole_max / 25)
    return {
        'rest_notch': rest['notch_px'],
        'lean_notch_mean': round(lean_notch_mean, 1),
        'rest_detached_px': rest['detached_px'],
        'detached_max_px': int(detached_max),
        'detached_excess_px': int(detached_excess),
        'hole_max_px': int(hole_max),
        'signature': sig_out,
        'penalties': {'signature': round(sig_pen, 2),
                      'detached_large': round(det_pen, 2),
                      'notch': round(notch_pen, 2),
                      'holes': round(hole_pen, 2)},
    }


def dynamic_score(path, signature=None):
    frames = load_frames(path)
    sample_idx = list(range(0, len(frames), 6))
    mets = [frame_metrics(frames[i]) for i in sample_idx]
    speckle = float(np.mean([m[0] for m in mets]))
    detached = float(np.mean([m[1] for m in mets]))
    areas = np.array([m[2] for m in mets], float)
    lean_idx = [i for i in sample_idx if 0.40 <= i / len(frames) <= 0.56]
    lean = [frame_metrics(frames[i]) for i in lean_idx] or mets
    ratio = glove_outline_ratio(frames)
    speckle_pen = min(3.5, max(0.0, speckle - 1) * 0.30)
    detached_pen = min(3.0, detached * 0.50)
    glove_pen = max(0.0, 0.5 - ratio) * 2 if ratio is not None else 0.0
    arm = armpit_metrics(frames)
    armpit_pen = (min(4.0, max(0.0, arm['lean_mean'] - 8) * 0.06
                      + max(0.0, arm['lean_max'] - 35) * 0.02)
                  if arm is not None else 0.0)
    full = fullimage_metrics(frames, signature)
    dyn = round(max(0.0, 10 - speckle_pen - detached_pen - glove_pen
                    - armpit_pen - sum(full['penalties'].values())), 2)
    return {
        'frames': len(frames), 'sampled': len(sample_idx),
        'speckle_avg': round(speckle, 2),
        'detached_avg': round(detached, 2),
        'lean_speckle_avg': round(float(np.mean([m[0] for m in lean])), 2),
        'lean_detached_avg': round(float(np.mean([m[1] for m in lean])), 2),
        'glove_outline_ratio': ratio,
        'fg_area_cv': round(float(areas.std() / areas.mean()), 3),
        'armpit': arm,
        'fullimage': full,
        'penalties': {'speckle': round(speckle_pen, 2),
                      'detached': round(detached_pen, 2),
                      'glove': round(glove_pen, 2),
                      'armpit': round(armpit_pen, 2),
                      **full['penalties']},
        'completeness': dyn,
        'dynamic': dyn,  # v1 alias
        'completeness_verdict': 'pass' if dyn >= 6 else 'fail',
        'dynamic_verdict': 'pass' if dyn >= 6 else 'fail',
    }


if __name__ == '__main__':
    # usage: dynamic_score.py dance.gif [cheeked|bangboo]
    sig = SIGNATURE_PRESETS.get(sys.argv[2]) if len(sys.argv) > 2 else None
    print(json.dumps(dynamic_score(sys.argv[1], sig), indent=1))
