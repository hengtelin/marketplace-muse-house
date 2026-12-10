#!/usr/bin/env python3
"""Motion-quality metrics for a rig demo GIF (any character).

Method
------
The demo GIF is 512x320 = 2x nearest-neighbour of the 256x160 rig stage.
Stored GIF frames may be fewer than 350 because identical consecutive
frames are merged into one stored frame with a longer duration.  We
expand by duration/40ms back to the full 350-frame / 14 s timeline
(frame i is at t = i*0.04 s), then downscale by taking every 2nd pixel
(exact inverse of the 2x nearest upscale) so all counts are rig pixels.

Figure mask per frame: pixels whose max RGB channel >= 32 (drops the
black background and the near-black floor shadow), restricted to rows
above the floor line (y < floor_y, default 152; the OUT2 floor line
itself would otherwise join the figure into one 256-px-wide component),
then the largest 8-connected component (drops sparkles and the prop
while it rests on the floor; a held prop touches the paw and is part
of the component, same for every character).

Metrics (per frame, rig resolution):
  notch        background px inside the figure bbox with >=3 figure
               neighbours in the 8-neighbourhood (tears / ragged
               concavities).  Natural concavities (between ears,
               armpits) contribute a baseline for every character.
  notch_deep   same with >=6 figure neighbours (near-enclosed tears).
  broken_outline
               silhouette boundary px (figure px with a 4-neighbour
               background px) classified as fill-coloured: closer to
               --fill than to --outline AND within 80 RGB units of
               --fill (so a pink dress / blond hair edge on a control
               character is not counted as exposed fill).  Also
               reported as a fraction of boundary px.
  flicker      symmetric difference of the figure mask vs the previous
               frame, normalised by mean mask area.  (Frame 0 has no
               predecessor and is excluded from flicker stats.)
  toggle       px whose figure/background state at frame i differs
               from both i-1 and i+1 (A-B-A blinking), counted at i.
  second_component
               size of the second-largest figure component (px).
               A limb tearing away from the torso shows up here as
               hundreds of px; a resting prop is ~65 px.  Also
               n_components_gt20.
  blue_flicker supplementary: symmetric difference of the
               outline-coloured mask (within 80 units of --outline)
               vs previous frame, normalised by mean outline area.
               Catches outline strokes vanishing/thickening in place
               even when the silhouette itself holds.

Usage:
  python3 motion_quality.py previews_<name>_v1.gif \
      --outline <hex> --fill <hex> --label <name>_v1 \
      --json metrics_<name>_v1.json --csv metrics_<name>_v1.csv
"""
import argparse
import csv
import json
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

FRAME_MS = 40


def hexrgb(s):
    s = s.lstrip("#")
    return np.array([int(s[i:i + 2], 16) for i in (0, 2, 4)], dtype=float)


def load_frames(path):
    """Expand a demo GIF to the full 40 ms timeline at rig resolution."""
    im = Image.open(path)
    frames = []
    for i in range(im.n_frames):
        im.seek(i)
        dur = im.info.get("duration", FRAME_MS) or FRAME_MS
        reps = max(1, int(round(dur / FRAME_MS)))
        arr = np.asarray(im.convert("RGB"))
        if arr.shape[1] == 512 and arr.shape[0] == 320:
            arr = arr[::2, ::2]          # exact inverse of 2x nearest
        frames.extend([arr] * reps)
    return frames


def figure_mask(arr, floor_y):
    cand = arr.max(axis=2) >= 32
    cand[floor_y:, :] = False
    lab, n = ndimage.label(cand, structure=np.ones((3, 3), int))
    if n == 0:
        return cand, 0, 0
    sizes = sorted(ndimage.sum(cand, lab, range(1, n + 1)).tolist(),
                   reverse=True)
    second = int(sizes[1]) if len(sizes) > 1 else 0
    n_gt20 = int(sum(1 for v in sizes if v > 20))
    return lab == (1 + int(np.argmax(
        ndimage.sum(cand, lab, range(1, n + 1))))), second, n_gt20


def analyse(path, outline, fill, floor_y):
    frames = load_frames(path)
    masks, rows = [], []
    cross = np.array([[0, 1, 0], [1, 1, 1], [0, 1, 0]], bool)
    for i, arr in enumerate(frames):
        mask, second, n_gt20 = figure_mask(arr, floor_y)
        masks.append(mask)
        ys, xs = np.nonzero(mask)
        y0, y1, x0, x1 = ys.min(), ys.max(), xs.min(), xs.max()
        # neighbour counts of background px inside the bbox
        cnt = ndimage.convolve(mask.astype(np.int32),
                               np.ones((3, 3), np.int32), mode="constant") - mask
        inside = np.zeros_like(mask)
        inside[y0:y1 + 1, x0:x1 + 1] = True
        bg_in = inside & ~mask
        notch = int((bg_in & (cnt >= 3)).sum())
        notch_deep = int((bg_in & (cnt >= 6)).sum())
        # silhouette boundary + colour classification
        eroded = ndimage.binary_erosion(mask, structure=cross, border_value=0)
        boundary = mask & ~eroded
        bcols = arr[boundary].astype(float)
        d_out = np.sqrt(((bcols - outline) ** 2).sum(axis=1))
        d_fill = np.sqrt(((bcols - fill) ** 2).sum(axis=1))
        broken = int(((d_fill < d_out) & (d_fill <= 80)).sum())
        # outline-coloured mask (whole frame, for stroke flicker)
        d_all = np.sqrt(((arr.astype(float) - outline) ** 2).sum(axis=2))
        omask = mask & (d_all <= 80)
        row = {
            "frame": i, "t": round(i * 0.04, 2),
            "area": int(mask.sum()), "boundary": int(boundary.sum()),
            "notch": notch, "notch_deep": notch_deep,
            "broken_outline": broken,
            "broken_frac": broken / max(1, int(boundary.sum())),
            "outline_px": int(omask.sum()),
            "second_component": second,
            "n_components_gt20": n_gt20,
            "_omask": omask,
        }
        rows.append(row)
    for i, row in enumerate(rows):
        if i == 0:
            row["flicker"] = None
            row["blue_flicker"] = None
        else:
            prev, cur = masks[i - 1], masks[i]
            row["flicker"] = float((prev ^ cur).sum()) / (0.5 * (prev.sum() + cur.sum()))
            po, co = rows[i - 1]["_omask"], row["_omask"]
            denom = 0.5 * (po.sum() + co.sum())
            row["blue_flicker"] = float((po ^ co).sum()) / denom if denom else 0.0
        if 0 < i < len(rows) - 1:
            row["toggle"] = int((masks[i] ^ masks[i - 1]).__and__(
                masks[i] ^ masks[i + 1]).sum())
        else:
            row["toggle"] = None
    for row in rows:
        del row["_omask"]
    return rows


def summarise(rows):
    keys = ["notch", "notch_deep", "broken_outline", "broken_frac",
            "flicker", "toggle", "blue_flicker", "second_component",
            "n_components_gt20", "area", "boundary", "outline_px"]
    out = {}
    for k in keys:
        vals = [(r[k], r["t"]) for r in rows if r[k] is not None]
        arr = np.array([v for v, _ in vals], dtype=float)
        worst_v, worst_t = max(vals)
        out[k] = {
            "mean": float(arr.mean()),
            "p95": float(np.percentile(arr, 95)),
            "worst": float(worst_v),
            "worst_t": worst_t,
        }
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("gif")
    ap.add_argument("--outline", default="1e40b8")
    ap.add_argument("--fill", default="f7f5ee")
    ap.add_argument("--floor-y", type=int, default=152)
    ap.add_argument("--label", default=None)
    ap.add_argument("--json", default=None)
    ap.add_argument("--csv", default=None)
    a = ap.parse_args()

    rows = analyse(a.gif, hexrgb(a.outline), hexrgb(a.fill), a.floor_y)
    summary = summarise(rows)
    label = a.label or a.gif
    print(f"{label}: {len(rows)} frames (expanded to 40 ms timeline), "
          f"rig resolution 256x160")
    print(f"{'metric':<16} {'mean':>10} {'p95':>10} {'worst':>10} {'worst_t':>8}")
    for k, s in summary.items():
        print(f"{k:<16} {s['mean']:>10.4f} {s['p95']:>10.4f} "
              f"{s['worst']:>10.4f} {s['worst_t']:>7.2f}s")
    if a.json:
        with open(a.json, "w") as f:
            json.dump({"label": label, "gif": a.gif,
                       "outline": a.outline, "fill": a.fill,
                       "frames": len(rows), "summary": summary,
                       "per_frame": rows}, f, indent=1)
        print("wrote", a.json)
    if a.csv:
        with open(a.csv, "w", newline="") as f:
            w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
            w.writeheader()
            w.writerows(rows)
        print("wrote", a.csv)
    return 0


if __name__ == "__main__":
    sys.exit(main())
