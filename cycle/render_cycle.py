#!/usr/bin/env python3
"""Render the template's full 238.4 s idle cycle for one character and
encode it to H.264 MP4 (25 fps, 512x320), like the Mapupu reference video.

usage: python3 render_cycle.py <mapupu|girl|ana|sketchy> [out.mp4] [sdf|rig2]
  fig (default sdf): which figure renderer to use.
    sdf  — the procedural SDF avatar (the shipped cycle; Mapupu must
           stay pixel-identical to the original merged renderer).
    rig2 — the Rig2 capture warp (rig_cycle_engine.c): the character's
           real pixels, driven by the cycle beat table in rig_cycle.c.
           Output defaults to <char>_firmware_idle_full_238s_rig2_v1.mp4.
Frames are written to a scratch dir under this directory and deleted
after encoding (they are ~2.8 GB for the full cycle). The rig2 binary
is built per translation unit because the template (128x80 stage) and
the rig engine (256x160 stage) need different muse_pixel.h headers.
"""
import os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
RIG = os.path.join(os.path.dirname(HERE), 'engine')

def cc(obj, src, incs):
    cmd = ['cc', '-O2', '-Wall'] + [x for inc in incs for x in ('-I', inc)] + \
          ['-c', src, '-o', obj]
    subprocess.check_call(cmd)

def build(exe):
    """One binary serves both figure renderers (runtime switch): the
    template TU always references the Rig2 entry points, so the SDF
    build links them too. Per-TU compiles because the template
    (128x80 stage) and the rig engine (256x160 stage) need different
    muse_pixel.h headers."""
    bdir = os.path.join(HERE, 'build_rig2')
    os.makedirs(bdir, exist_ok=True)
    objs = []
    # template TUs: template headers (128x80 stage)
    for src in ['anim_template.c', 'muse_pixel_template.c',
                'char_mapupu_cycle.c', 'char_girl_cycle.c', 'char_ana_cycle.c',
                'char_sketchy_cycle.c']:
        obj = os.path.join(bdir, src[:-2] + '.o')
        cc(obj, os.path.join(HERE, src), [HERE, os.path.join(HERE, 'include')])
        objs.append(obj)
    # rig2 wrapper: needs rig.h (256x160) and cycle_char.h
    obj = os.path.join(bdir, 'rig_cycle.o')
    cc(obj, os.path.join(HERE, 'rig_cycle.c'),
       [HERE, os.path.join(HERE, 'include'), RIG])
    objs.append(obj)
    # engine copy + rig characters: rig-generic headers only
    for src in ['rig_cycle_engine.c']:
        obj = os.path.join(bdir, src[:-2] + '.o')
        cc(obj, os.path.join(HERE, src), [HERE, RIG])
        objs.append(obj)
    for src in ['char_mapupu.c', 'char_girl.c', 'char_ana.c', 'char_sketchy.c']:
        obj = os.path.join(bdir, 'rig_' + src[:-2] + '.o')
        cc(obj, os.path.join(RIG, src), [RIG])
        objs.append(obj)
    subprocess.check_call(['cc', '-O2'] + objs + ['-lm', '-o', exe])

def build_sdf(exe):
    build(exe)

def build_rig2(exe):
    build(exe)

def main():
    char = sys.argv[1] if len(sys.argv) > 1 else 'mapupu'
    fig = sys.argv[3] if len(sys.argv) > 3 else 'sdf'
    assert fig in ('sdf', 'rig2'), 'fig must be sdf or rig2'
    default_out = f'{char}_firmware_idle_full_238s_rig2_v1.mp4' if fig == 'rig2' \
        else f'{char}_firmware_idle_full_238s_v1.mp4'
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, default_out)
    exe = os.path.join(HERE, 'anim_template')
    build(exe)
    frames_dir = os.path.join(HERE, f'frames_{char}_{fig}')
    if os.path.exists(frames_dir):
        shutil.rmtree(frames_dir)
    os.makedirs(frames_dir)
    cmd = [exe, char, frames_dir] + (['rig2'] if fig == 'rig2' else [])
    subprocess.check_call(cmd)
    subprocess.check_call(['ffmpeg', '-y', '-loglevel', 'error',
                           '-framerate', '25',
                           '-i', os.path.join(frames_dir, 'idle', '%03d.ppm'),
                           '-c:v', 'libx264', '-pix_fmt', 'yuv420p',
                           '-crf', '22', '-movflags', '+faststart', out])
    shutil.rmtree(frames_dir)
    print(out, os.path.getsize(out), 'bytes')

if __name__ == '__main__':
    main()
