import os, subprocess, sys, tempfile
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
def render(char, out_gif):
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, 'anim_generic')
        subprocess.check_call(['cc', '-O2', '-Wall', '-I', HERE,
                               os.path.join(HERE, 'anim_generic.c'),
                               os.path.join(HERE, 'rig_engine.c'),
                               os.path.join(HERE, 'char_mapupu.c'),
                               os.path.join(HERE, 'char_girl.c'),
                               os.path.join(HERE, 'char_ana.c'),
                               os.path.join(HERE, 'char_sketchy.c'),
                               '-lm', '-o', exe])
        frames_dir = os.path.join(tmp, 'frames')
        os.makedirs(frames_dir)
        subprocess.check_call([exe, char, frames_dir])
        d = os.path.join(frames_dir, 'idle')
        frames = [Image.open(os.path.join(d, f)).convert('RGB') for f in sorted(os.listdir(d))]
        strip = Image.new('RGB', (frames[0].width, frames[0].height * len(frames)))
        for i, f in enumerate(frames):
            strip.paste(f, (0, i * f.height))
        pal = strip.quantize(colors=256, method=Image.Quantize.MEDIANCUT)
        frames = [f.quantize(palette=pal, dither=Image.Dither.NONE) for f in frames]
        frames[0].save(out_gif, save_all=True, append_images=frames[1:], duration=40, loop=0, optimize=False)
        print(out_gif, len(frames), 'frames', frames[0].size)
if __name__ == '__main__':
    render(sys.argv[1], sys.argv[2])
