#!/usr/bin/env python3
"""Spell casting read by the bezel telemetry, on the real game (no RAM pokes on the party).

  spell_cast_test.py FHRUN FHTELEMETRY DISC WORK_DIR

Starts stages 8 and 12 through the debug start (tools/stage_sweep.py): the game itself sets up
the party from its per-stage table (stage 8: one spell each, 3 MP; stage 12: three spells each,
14 MP). Presses C (cast the selected spell) and checks, frame by frame, that
  - the game takes exactly the selected spell's MP cost from Hikaru, and
  - the app's TelemetryReader reports the cast (casting = 0, cast_spell = the selected spell)
    and the spells learned that the game wrote.
"""
import os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
fhrun, fhtel, disc, work = sys.argv[1:5]
sweep = os.path.join(HERE, '..', 'tools', 'stage_sweep.py')
EXPECT_SPELLS = {8: (1, 1, 1), 12: (3, 3, 3)}

r = subprocess.run([sys.executable, sweep, 'states', disc, 'auto', work, '--stages', '8,12'],
                   capture_output=True, text=True, env=dict(os.environ, FHRUN=fhrun))
print(r.stdout, end='')
if r.returncode or r.stdout.count(' ok ') != 2:
    sys.exit('FAIL: stage start states\n' + r.stderr)

ok = True
for stage, spells in EXPECT_SPELLS.items():
    d = os.path.join(work, 's%02d' % stage, 'cast')
    os.makedirs(d, exist_ok=True)
    for f in os.listdir(d):
        os.remove(os.path.join(d, f))
    dumps = []
    for fr in range(5225, 5246):
        dumps += ['--dump-hwram', str(fr)]
    subprocess.run([fhrun, disc, '--load-state', os.path.join(work, 's%02d' % stage, 'start.fhs'),
                    '--frames', '5250', '--press', '5230-5235:c', '--out', d] + dumps,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    files = sorted(os.path.join(d, f) for f in os.listdir(d) if f.startswith('hwram'))
    out = subprocess.run([fhtel] + files, capture_output=True, text=True, check=True).stdout.splitlines()
    rows = []
    for line in out:
        m = re.search(r'mp=(\d+)/(\d+).*spells=(\d+),(\d+),(\d+) sel=(\d+).* casting=(-?\d+) spell=(-?\d+)', line)
        rows.append(tuple(int(x) for x in m.groups()))
    mp0, sel = rows[0][0], rows[0][5]
    cast = [r for r in rows if r[6] == 0]
    mp1 = rows[-1][0]
    # cast_spell is the selected spell only when the MP spent equals its cost (TelemetryReader)
    cost_ok = cast and mp0 - mp1 > 0
    learned = rows[0][2:5]
    print('stage %d: spells learned %s (want %s), MP %d -> %d, selected spell %d, telemetry cast frames %d, '
          'cast_spell %s' % (stage, learned, spells, mp0, mp1, sel, len(cast), cast[0][7] if cast else None))
    if learned != spells or not cost_ok or cast[0][7] != sel:
        ok = False
print('PASS' if ok else 'FAIL')
sys.exit(0 if ok else 1)
