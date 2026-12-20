#!/usr/bin/env python3
"""The README GIFs, recorded from the app in real time, from the user's own disc.

  make_gifs.py DISC OUT_DIR [--only demo,menu,combat,cephiro]

Stages are started with the debug start (tools/stage_sweep.py), so the party is the one the
game itself sets for each stage: no RAM is poked. Each clip is firehearth --record at 30 pictures
per second driven by tests/gif/*.txt (--events-hz 60), encoded with ffmpeg (demo 20 fps, 720 px; the others 15 fps, 600 px).
The states and pictures stay in OUT_DIR/work (they hold the game's RAM and pictures: not for git).
"""
import argparse, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..')
APP = os.path.join(ROOT, 'build', 'firehearth')
FHRUN = os.path.join(ROOT, 'build', 'fhrun')
EV = os.path.join(ROOT, 'tests', 'gif')

# name: [(stage, events file, machine frames, prelude)]; a prelude (fhrun inputs file, frames)
# plays the stage on fhrun first (through a dialogue, say) and the clip starts from there.
GIFS = {
    'demo': [(12, 'demo.txt', 500, None)],
    'menu': [(6, 'menu.txt', 260, None)],
    'combat': [(54, 'combat.txt', 360, ('dialogue_skip.txt', 800)), (67, 'mecha.txt', 270, None)],
    'cephiro': [(s, 'walk.txt', 110, None) for s in (8, 6, 13, 20, 26, 35, 47)],
}
SKIP = 3    # the first pictures of a clip show the app's test card, before the machine's first frame
FILTER = ('fps=%d,scale=%d:-1:flags=lanczos,split[a][b];[a]palettegen=max_colors=%d:stats_mode=diff[p];'
          '[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle')


def dark(path):
    from PIL import Image
    im = Image.open(path).convert('L')
    w, h = im.size
    game = im.crop((w * 17 // 100, 0, w * 83 // 100, h))     # the 4:3 picture inside the bezel
    return sum(game.resize((32, 32)).getdata()) / 1024 < 12


def record(state, events, frames, out):
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):
        os.remove(os.path.join(out, f))
    shutil.copy(os.path.join(ROOT, 'settings.ini'), os.path.join(out, '..', 'settings.ini')) \
        if os.path.exists(os.path.join(ROOT, 'settings.ini')) else None
    subprocess.run([APP, '--hle-bios', '--load-state', state, '--events', os.path.join(EV, events),
                    '--events-hz', '60', '--record', out, '--record-fps', '30', '--frames', str(frames)],
                   cwd=os.path.dirname(out), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    return sorted(os.path.join(out, f) for f in os.listdir(out))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('disc'); ap.add_argument('out')
    ap.add_argument('--only', default=','.join(GIFS))
    a = ap.parse_args()
    work = os.path.join(a.out, 'work')
    names = a.only.split(',')
    stages = sorted({s for n in names for s, _, _, _ in GIFS[n]})
    subprocess.run([sys.executable, os.path.join(HERE, 'stage_sweep.py'), 'states', a.disc, 'auto', work,
                    '--stages', ','.join(map(str, stages))], check=True)
    for n in names:
        seq = os.path.join(work, 'gif_' + n)
        if os.path.isdir(seq):
            shutil.rmtree(seq)
        os.makedirs(seq)
        k = 0
        for i, (stage, events, frames, pre) in enumerate(GIFS[n]):
            state = os.path.join(work, 's%02d' % stage, 'start.fhs')
            if pre:
                start = 5201       # stage_sweep's states are taken after frame 5200
                pstate = os.path.join(work, 's%02d' % stage, 'pre_%s.fhs' % n)
                subprocess.run([FHRUN, a.disc, '--native', '--load-state', state, '--inputs', os.path.join(EV, pre[0]),
                                '--frames', str(start + pre[1] + 1), '--save-state-at', str(start + pre[1]), pstate],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
                state = pstate
            pics = record(state, events, frames, os.path.join(work, 'rec_%s_%d' % (n, i)))[SKIP:]
            while pics and dark(pics[0]):      # a stage fading in: start at its first picture
                pics.pop(0)
            while pics and dark(pics[-1]):     # or fading out (an exit walked into)
                pics.pop()
            for p in pics:
                os.replace(p, os.path.join(seq, '%06d.bmp' % k))
                k += 1
        gif = os.path.join(a.out, 'recomp_%s.gif' % n)
        subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-framerate', '30', '-i', os.path.join(seq, '%06d.bmp'),
                        '-vf', FILTER % ((20, 720, 200) if n == 'demo' else (15, 600, 192)), gif], check=True)
        print('%s: %d pictures, %.1f MB' % (gif, k, os.path.getsize(gif) / 1e6))


if __name__ == '__main__':
    main()
