#!/usr/bin/env python3
"""Mechanical gates for a contributed character submission folder.

Usage:
    python3 characters/check_character.py characters/<name>
    python3 characters/check_character.py /path/to/<name> [--control GIF]
                                            [--outline #RRGGBB] [--fill #RRGGBB]

A submission folder (see CONTRIBUTING.md) contains:
    brief.md                       frame choice, measured proportions,
                                   deviation register; optionally lines
                                   "outline: #RRGGBB" / "fill: #RRGGBB"
                                   for the motion metric
    make_<name>.py                 draws the rest capture
    char_<name>.c                  rig character data (CHAR_<NAME>)
    char_<name>_cycle.c            238.4 s cycle character data
    chars/<name>/rest_shape.h      generated rest capture (indices+mask)
    chars/<name>/landmarks.json    measured landmarks
    previews_<name>_v<N>.gif       14 s demo, 512x320, versioned name
    registry.txt                   firmware registry entry snippet

Gates (each prints PASS/FAIL with numbers; exit 0 only if all pass):
    files       required files present, brief sections present
    demo        GIF is 512x320 and ~14 s
    census      freshly compiled census over the demo loop,
                MAX interior == 0 (incl. the deep-lean window)
    rest        rest identity: rendered neutral figure px count vs
                rest-capture mask px count (small gap-fill additions
                allowed, missing pixels are not)
    motion      engine/motion_quality.py on the demo GIF; notch_deep,
                toggle and flicker mean/p95 must not exceed 2x the
                solid-fill control (default samples/previews_ana_v4.gif)

Prerequisites: cc, python3 with Pillow and numpy. No ffmpeg needed.
This script is the mechanical floor, not the review: the adversarial
review loop and likeness scorecard in
skill/character_creation/SKILL.md are still mandatory.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ENGINE = os.path.join(REPO, "engine")

results = []


def gate(name, ok, detail):
    results.append((name, ok))
    print(f"[{'PASS' if ok else 'FAIL'}] {name}: {detail}")
    return ok


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def check_files(folder, name):
    required = [
        "brief.md",
        f"make_{name}.py",
        f"char_{name}.c",
        f"char_{name}_cycle.c",
        os.path.join("chars", name, "rest_shape.h"),
        os.path.join("chars", name, "landmarks.json"),
        "registry.txt",
    ]
    missing = [r for r in required if not os.path.isfile(os.path.join(folder, r))]
    gifs = sorted(
        f for f in os.listdir(folder)
        if re.fullmatch(rf"previews_{re.escape(name)}_v\d+\.gif", f)
    ) if os.path.isdir(folder) else []
    if not gifs:
        missing.append(f"previews_{name}_v<N>.gif")
    if missing:
        gate("files", False, "missing: " + ", ".join(missing))
        return None
    brief = read(os.path.join(folder, "brief.md")).lower()
    sections = [s for s in ("frame", "proportion", "deviation") if s not in brief]
    if sections:
        gate("files", False, "brief.md missing section(s): " + ", ".join(sections))
        return None
    registry = read(os.path.join(folder, "registry.txt"))
    if "S_CHARACTERS" not in registry:
        gate("files", False, "registry.txt has no S_CHARACTERS entry")
        return None
    gate("files", True, f"all required files present; demo={gifs[-1]}")
    return os.path.join(folder, gifs[-1])


def check_demo(gif):
    try:
        from PIL import Image
    except ImportError:
        return gate("demo", False, "Pillow not installed (pip install Pillow)")
    im = Image.open(gif)
    frames, total_ms = 0, 0
    try:
        while True:
            frames += 1
            total_ms += im.info.get("duration", 40)
            im.seek(im.tell() + 1)
    except EOFError:
        pass
    ok = im.size == (512, 320) and 12000 <= total_ms <= 16000
    return gate("demo", ok,
                f"{im.size[0]}x{im.size[1]}, {frames} stored frames, "
                f"{total_ms / 1000:.1f}s (want 512x320, ~14s)")


HARNESS = r"""
#include <stdio.h>
#include "rig.h"
extern const rig_char_t CHAR_%(upper)s;
int main(void) {
    rig_set_character(&CHAR_%(upper)s);
    muse_pixel_set_size(512);
    /* rest identity: neutral figure px */
    muse_pose_t rest = {.mode = MUSE_MODE_IDLE, .t = 0, .mode_t = 0,
                        .level = 0, .happy = 0};
    muse_pixel_render(&rest);
    int nfig, minx, miny, maxx, maxy;
    rig_figure_stats(&nfig, &minx, &miny, &maxx, &maxy);
    printf("REST_FIG_PX %%d bbox %%d %%d %%d %%d\n", nfig, minx, miny, maxx, maxy);
    int mx = 0; float arg = 0;
    for (float t = 0; t <= 14.001f; t += 0.4f) {
        muse_pose_t pose = {.mode = MUSE_MODE_IDLE, .t = t, .mode_t = t,
                            .level = 0, .happy = 0};
        muse_pixel_render(&pose);
        int enc, ncomp, mxcomp; char detail[512];
        rig_census(&enc, &ncomp, &mxcomp, detail, sizeof detail);
        if (enc > mx) { mx = enc; arg = t; }
    }
    printf("MAX interior=%%d at t=%%.1f\n", mx, arg);
    return 0;
}
"""


def check_census_and_rest(folder, name):
    upper = name.upper()
    with tempfile.TemporaryDirectory() as tmp:
        for f in ("rig.h", "muse_pixel.h", "muse_state.h", "rig_engine.c"):
            shutil.copy(os.path.join(ENGINE, f), tmp)
        shutil.copy(os.path.join(folder, f"char_{name}.c"), tmp)
        shutil.copytree(os.path.join(folder, "chars"),
                        os.path.join(tmp, "chars"))
        with open(os.path.join(tmp, "harness.c"), "w") as f:
            f.write(HARNESS % {"upper": upper})
        exe = os.path.join(tmp, "harness")
        build = subprocess.run(
            ["cc", "-O2", "-Wall", "-I", tmp,
             os.path.join(tmp, "harness.c"), os.path.join(tmp, "rig_engine.c"),
             os.path.join(tmp, f"char_{name}.c"), "-lm", "-o", exe],
            capture_output=True, text=True)
        if build.returncode != 0:
            gate("census", False, "compile failed:\n" + build.stderr[-2000:])
            gate("rest", False, "compile failed (see census)")
            return
        out = subprocess.run([exe], capture_output=True, text=True).stdout
    m = re.search(r"MAX interior=(\d+) at t=([\d.]+)", out)
    if not m:
        gate("census", False, "no census output: " + out[-500:])
    else:
        gate("census", int(m.group(1)) == 0,
             f"MAX interior={m.group(1)} at t={m.group(2)} (want 0)")
    # rest identity: mask px in capture vs rendered neutral figure px.
    # Gap fill may add outline px at the silhouette; missing px fail.
    shape = read(os.path.join(folder, "chars", name, "rest_shape.h"))
    msk = re.search(r"REST_MSK\[[^\]]*\]\s*=\s*\{([^}]*)\}", shape)
    mfig = re.search(r"REST_FIG_PX (\d+)", out)
    if not msk or not mfig:
        gate("rest", False, "could not parse rest_shape.h mask or harness output")
        return
    mask_px = sum(1 for v in msk.group(1).split(",") if v.strip() not in ("", "0"))
    fig_px = int(mfig.group(1))
    gate("rest", fig_px >= mask_px,
         f"capture mask {mask_px} px, rendered neutral figure {fig_px} px "
         f"(additions are gap-fill; fewer = missing pixels)")


def motion_summary(gif, outline, fill, tmp, label):
    js = os.path.join(tmp, label + ".json")
    cmd = [sys.executable, os.path.join(ENGINE, "motion_quality.py"), gif,
           "--label", label, "--json", js]
    if outline:
        cmd += ["--outline", outline]
    if fill:
        cmd += ["--fill", fill]
    run = subprocess.run(cmd, capture_output=True, text=True)
    if run.returncode != 0 or not os.path.isfile(js):
        return None, (run.stdout + run.stderr)[-1000:]
    with open(js) as f:
        return json.load(f)["summary"], ""


def check_motion(folder, name, gif, control, outline, fill):
    brief = read(os.path.join(folder, "brief.md"))
    if not outline:
        m = re.search(r"outline:\s*(#[0-9a-fA-F]{6})", brief)
        outline = m.group(1) if m else None
    if not fill:
        m = re.search(r"fill:\s*(#[0-9a-fA-F]{6})", brief)
        fill = m.group(1) if m else None
    with tempfile.TemporaryDirectory() as tmp:
        cand, err = motion_summary(gif, outline, fill, tmp, name)
        if cand is None:
            return gate("motion", False, "motion_quality failed: " + err)
        ctrl, err = motion_summary(control, None, None, tmp, "control")
        if ctrl is None:
            return gate("motion", False, "control metric failed: " + err)
    bad = []
    for metric in ("notch_deep", "toggle", "flicker"):
        for stat in ("mean", "p95"):
            c, k = cand[metric][stat], ctrl[metric][stat]
            if c > 2.0 * k and c - k > 1e-9:
                bad.append(f"{metric}.{stat} {c:.3f} > 2x control {k:.3f}")
    detail = "; ".join(
        f"{m} mean {cand[m]['mean']:.3f} (control {ctrl[m]['mean']:.3f})"
        for m in ("notch_deep", "toggle", "flicker"))
    if bad:
        detail += " | OVER: " + "; ".join(bad)
    return gate("motion", not bad, detail)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("folder", help="submission folder characters/<name>")
    ap.add_argument("--control", default=os.path.join(
        REPO, "samples", "previews_ana_v4.gif"),
        help="solid-fill control demo GIF")
    ap.add_argument("--outline", help="outline colour #RRGGBB for motion metric")
    ap.add_argument("--fill", help="fill colour #RRGGBB for motion metric")
    args = ap.parse_args()
    folder = os.path.abspath(args.folder)
    name = os.path.basename(folder.rstrip("/"))
    if not re.fullmatch(r"[a-z][a-z0-9_]*", name):
        print(f"FAIL: folder name {name!r} must be lowercase [a-z][a-z0-9_]*")
        return 1
    print(f"Checking {name} in {folder}")
    gif = check_files(folder, name)
    if gif is None:
        print("RESULT: FAIL (fix files first)")
        return 1
    check_demo(gif)
    check_census_and_rest(folder, name)
    check_motion(folder, name, gif, args.control, args.outline, args.fill)
    ok = all(passed for _, passed in results)
    print("RESULT:", "PASS" if ok else "FAIL",
          f"({sum(p for _, p in results)}/{len(results)} gates)")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
