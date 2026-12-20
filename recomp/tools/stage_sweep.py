#!/usr/bin/env python3
"""Start the game in every stage (debug start) and save a state there.

From a save state taken in the opening movie with the debug flag 0x060BFBB8 set,
writing the stage number 0x060BFBCC makes the game start that stage, with the party
set up by the game itself from its per-stage table (FUN_0601cd1c).

  stage_sweep.py movie  DISC - OUT_DIR                 # OUT_DIR/movie.fhs from power-on
  stage_sweep.py states DISC MOVIE_STATE|auto OUT_DIR [--frames N] [--stages 1,2,...]
  stage_sweep.py profile|verify|av DISC MOVIE_STATE|- OUT_DIR [--length N] [--stages ...]

The states hold the game's RAM, so they are made from the user's disc and never committed.
"""
import argparse, os, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
FHRUN = os.environ.get('FHRUN') or os.path.join(HERE, '..', 'build', 'fhrun')
INPUTS = os.path.join(HERE, '..', 'tests', 'gameplay_inputs.txt')

# stage lists per overlay (0x06056AA4 in the USA boot program)
OVERLAYS = {0: [0, 43], 1: [1, 2, 4], 2: [5, 70, 7, 8, 51], 3: [9, 10, 52, 50],
            4: [13, 68, 73, 76, 81, 47, 72], 5: [14, 54, 17, 56], 6: [18, 6, 15, 19],
            7: [20, 48, 21, 69], 8: [26, 74, 27, 59], 9: [28, 29, 60], 10: [33, 16, 34, 75, 62],
            11: [35, 11, 36, 63], 12: [40, 66, 45, 12], 13: [41, 67, 42], 14: [39, 65], 15: [3]}
ALL = sorted(s for l in OVERLAYS.values() for s in l)


def rd(m, a, n):
    return m[a - 0x06000000:a - 0x06000000 + n]


def one(disc, movie, out, stage, frames):
    d = os.path.join(out, 's%02d' % stage)
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, 'poke.txt'), 'w') as f:
        f.write('60bfbb8 1\n60bfbcc %x\n60bfbcd %x\n' % (stage >> 8, stage & 255))
    cmd = [FHRUN, disc, '--native', '--load-state', movie, '--poke-file', os.path.join(d, 'poke.txt'),
           '--inputs', INPUTS, '--frames', str(frames + 1), '--save-state-at', str(frames),
           os.path.join(d, 'start.fhs'), '--snap', str(frames), '--dump-hwram', str(frames), '--out', d]
    subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        m = open(os.path.join(d, 'hwram%05d.bin' % frames), 'rb').read()
    except OSError:
        return stage, None
    ovl = struct.unpack('>I', rd(m, 0x060D0000, 4))[0]
    st = struct.unpack('>h', rd(m, 0x060BFBCC, 2))[0]
    party = rd(m, 0x060BFC4A, 30).hex()
    return stage, (st, ovl, party)


# Played in a loop from the stage's start: talk/attack, walk the four ways, cast (C),
# charge (X held), switch knight (L, R), swing again. (frame offset, length, button)
PATTERN = [(0, 6, 'a'), (20, 60, 'up'), (85, 6, 'a'), (100, 6, 'c'), (130, 50, 'left'),
           (185, 6, 'a'), (200, 40, 'x'), (250, 50, 'down'), (305, 6, 'r'), (320, 6, 'c'),
           (340, 50, 'right'), (395, 6, 'a'), (410, 6, 'l'), (430, 6, 'start'), (470, 6, 'start'),
           (490, 6, 'b')]
PERIOD = 500


def write_inputs(path, start, frames):
    with open(path, 'w') as f:
        for base in range(start, start + frames, PERIOD):
            for off, n, b in PATTERN:
                if base + off < start + frames:
                    f.write('%d-%d:%s\n' % (base + off, base + off + n - 1, b))


def verify(disc, out, stage, start, frames, mode):
    d = os.path.join(out, 's%02d' % stage)
    inp = os.path.join(d, 'inputs.txt')
    write_inputs(inp, start + 1, frames)
    end = start + 1 + frames
    cmd = [FHRUN, disc, '--' + mode, '--load-state', os.path.join(d, 'start.fhs'), '--inputs', inp,
           '--frames', str(end), '--snap', str(end - 1), '--dump-hwram', str(end - 1),
           '--interp-map', os.path.join(d, 'interp_%s.txt' % mode), '--out', d]
    r = subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    with open(os.path.join(d, '%s.log' % mode), 'w') as f:
        f.write(r.stderr)
    tail = [l for l in r.stderr.splitlines() if 'native:' in l or 'divergen' in l.lower()]
    return stage, r.returncode, tail[-1] if tail else r.stderr[-300:]


def profile(disc, movie, out, stage, start, frames):
    """Interpreter run from the movie state through the stage start and FRAMES of play,
    recording block entries (boot program and overlays) for tools/sh2recomp.py."""
    d = os.path.join(out, 's%02d' % stage)
    os.makedirs(d, exist_ok=True)
    poke = os.path.join(d, 'poke.txt')
    with open(poke, 'w') as f:
        f.write('60bfbb8 1\n60bfbcc %x\n60bfbcd %x\n' % (stage >> 8, stage & 255))
    inp = os.path.join(d, 'profile_inputs.txt')
    write_inputs(inp, start + 1, frames)
    with open(INPUTS) as f:
        early = [l for l in f if l[:1].isdigit() and int(l.split('-')[0]) < start]
    with open(inp) as f:
        late = f.readlines()
    with open(inp, 'w') as f:
        f.writelines(early + late)
    prof = os.path.join(d, 'profile.txt')
    if os.path.exists(prof):
        os.remove(prof)
    cmd = [FHRUN, disc, '--load-state', movie, '--poke-file', poke, '--inputs', inp,
           '--frames', str(start + 1 + frames), '--profile', prof, '--out', d]
    r = subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    n = sum(1 for _ in open(prof)) if os.path.exists(prof) else 0
    return stage, r.returncode, '%d profile lines' % n


def av_run(disc, out, stage, start, frames, mode):
    d = os.path.join(out, 's%02d' % stage)
    o = os.path.join(d, 'av_' + mode)
    os.makedirs(o, exist_ok=True)
    inp = os.path.join(d, 'inputs.txt')
    write_inputs(inp, start + 1, frames)
    cmd = [FHRUN, disc, '--load-state', os.path.join(d, 'start.fhs'), '--inputs', inp,
           '--frames', str(start + 1 + frames), '--snap-every', '50', '--wav', os.path.join(o, 'out.wav'),
           '--out', o]
    if mode == 'native':
        cmd.insert(2, '--native')
    subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def av_compare(disc, out, stage, start, frames):
    """Pictures every 50 frames and the sound output, native against the interpreter."""
    for mode in ('native', 'interpret'):
        av_run(disc, out, stage, start, frames, mode)
    d = os.path.join(out, 's%02d' % stage)
    a, b = os.path.join(d, 'av_native'), os.path.join(d, 'av_interpret')
    pics = sorted(f for f in os.listdir(b) if f.endswith('.ppm'))
    diff = [f for f in pics if not os.path.exists(os.path.join(a, f)) or
            open(os.path.join(a, f), 'rb').read() != open(os.path.join(b, f), 'rb').read()]
    wa, wb = (open(os.path.join(x, 'out.wav'), 'rb').read() if os.path.exists(os.path.join(x, 'out.wav')) else b''
              for x in (a, b))
    ok = not diff and wa == wb and pics and wa
    return stage, 0 if ok else 1, '%d pictures, %d differ; audio %d bytes, %s' % (
        len(pics), len(diff), len(wb), 'identical' if wa == wb and wa else 'DIFFERS')


def make_movie(disc, out):
    """From power-on with the HLE BIOS: New Game (tests/gameplay_inputs.txt), then the debug
    flag set at the title; a state at frame 3600, inside the opening movie."""
    os.makedirs(out, exist_ok=True)
    title, movie = os.path.join(out, 'title.fhs'), os.path.join(out, 'movie.fhs')
    subprocess.run([FHRUN, disc, '--native', '--inputs', INPUTS, '--frames', '2991', '--save-state-at', '2990', title],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    poke = os.path.join(out, 'debug_flag.txt')
    with open(poke, 'w') as f:
        f.write('60bfbb8 1\n')
    subprocess.run([FHRUN, disc, '--native', '--load-state', title, '--poke-file', poke, '--inputs', INPUTS,
                    '--frames', '3601', '--save-state-at', '3600', movie],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    return movie


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('cmd', choices=['movie', 'states', 'verify', 'profile', 'av'])
    ap.add_argument('--mode', default='verify', choices=['verify', 'native', 'interpret'])
    ap.add_argument('disc'); ap.add_argument('movie'); ap.add_argument('out')
    ap.add_argument('--frames', type=int, default=5200)
    ap.add_argument('--length', type=int, default=1500, help='frames played per stage (verify)')
    ap.add_argument('--stages', default=None)
    ap.add_argument('-j', type=int, default=os.cpu_count())
    a = ap.parse_args()
    stages = [int(x) for x in a.stages.split(',')] if a.stages else ALL
    if a.cmd == 'movie':
        # MOVIE_STATE is unused; the state is written to OUT/movie.fhs
        print(make_movie(a.disc, a.out))
        return
    if a.movie == 'auto':
        a.movie = make_movie(a.disc, a.out)
    if a.cmd == 'av':
        bad = 0
        with ThreadPoolExecutor(a.j) as ex:
            for stage, rc, tail in ex.map(lambda s: av_compare(a.disc, a.out, s, a.frames, a.length), stages):
                bad += rc != 0
                print('stage %2d: %s  %s' % (stage, 'ok' if rc == 0 else 'FAIL', tail), flush=True)
        print('%d stages, %d failed' % (len(stages), bad))
        sys.exit(1 if bad else 0)
    if a.cmd == 'profile':
        with ThreadPoolExecutor(a.j) as ex:
            for stage, rc, tail in ex.map(lambda s: profile(a.disc, a.movie, a.out, s, a.frames, a.length), stages):
                print('stage %2d: rc %d  %s' % (stage, rc, tail), flush=True)
        return
    if a.cmd == 'verify':
        # MOVIE_STATE is unused here; the states are OUT/sNN/start.fhs from 'states'
        bad = 0
        with ThreadPoolExecutor(a.j) as ex:
            for stage, rc, tail in ex.map(lambda s: verify(a.disc, a.out, s, a.frames, a.length, a.mode), stages):
                bad += rc != 0
                print('stage %2d: rc %d  %s' % (stage, rc, tail), flush=True)
        print('%d stages, %d failed' % (len(stages), bad))
        sys.exit(1 if bad else 0)
    with ThreadPoolExecutor(a.j) as ex:
        for stage, r in ex.map(lambda s: one(a.disc, a.movie, a.out, s, a.frames), stages):
            if r is None:
                print('stage %2d: no dump' % stage)
            else:
                want = next(o for o, l in OVERLAYS.items() if stage in l)
                st, ovl, party = r
                ok = st == stage and ovl == (0x80000000 | want)
                print('stage %2d: now %2d overlay %08x (want OL%02d) %s party %s' %
                      (stage, st, ovl, want, 'ok' if ok else 'MISMATCH', party))


if __name__ == '__main__':
    main()
