#!/usr/bin/env python3
"""bench.py: the installed app against a test build on the same benchmark route, frame by frame.

    python3.14 homebrew/bench.py --a "<installed app>" --b "<test app>" --out <folder> [--runs 2]

Runs games/totk/scripts/bench_run.py (an agent session that loads the newest save and flies the camera along a route,
every game frame's time recorded) in the order A B B A (--runs 2; 1: A B), so warm-up and heat fall on both sides
alike, with the route in bench_route.json (make_bench_route.py: orbits over Kakariko, Korok Forest, Hateno and the plain
where the save stands, a flight over Hyrule Field; the starts are at the ground's height, as the route waits for Link
to land there), the player's mods (TOTK_ROMFS_MODS) and one frame-rate ceiling for both (240, so neither app's default
limits it). The time of day is not set (bench_run's clock search knows 1.2.1's clock only): every run loads the same
save. Prints each scene's average FPS, 1% / 0.1% lows and long frames for A and B, and passes unless B's average FPS
over the route is more than 8% below A's or its 1% low more than 20% below (one run of the same app varies by up to
6% in average FPS on a MacBook Pro M5). result.json in the folder."""
import argparse
import json
import statistics
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[0]
DATA = Path.home() / 'Library/Application Support/MacNativeGames/TOTK'


def one(app, out):
    """One bench_run.py run (in a child process: bench_run exits on failure)."""
    cmd = [sys.executable, str(HERE / 'bench.py'), '--one', '--a', str(app), '--out', str(out)]
    return subprocess.run(cmd, check=False).returncode == 0


def run_one(app, out):
    sys.path.insert(0, str(REPO / 'games/totk/scripts'))
    import bench_run
    bench_run.SCENE_HOUR.update({'Hateno': 15, 'Hyrule Field': 10, 'Plains': 12})
    bench_run.find_clock = lambda s, attempts=8: None   # every run loads the same save: the same time of day
    sys.argv = ['bench_run.py', '--app', str(app), '--out', str(out), '--route-file', str(HERE / 'bench_route.json'),
                '--scenes', 'all', '--save', 'own', '--env', 'TOTK_UNCAPPED_HZ=240',
                '--env', f'TOTK_ROMFS_MODS={DATA / "mods/v143"}', '--env', 'TOTK_IGNORE_USER_INPUT=1']
    bench_run.main()


def compare(a_runs, b_runs):
    rows = {r: {row['segment']: row for row in json.loads((Path(r) / 'report.json').read_text())} for r in a_runs + b_runs}
    lines = ['| Scene | A avg FPS | B avg FPS | A 1% low | B 1% low | A spikes >=50 ms | B spikes |', '|---|---|---|---|---|---|---|']
    mean = lambda side, scene, key: statistics.mean(rows[r][scene][key] for r in side if scene in rows[r])
    for scene in rows[a_runs[0]]:
        lines.append(f"| {scene} | {mean(a_runs, scene, 'avg_fps'):.1f} | {mean(b_runs, scene, 'avg_fps'):.1f} | "
                     f"{mean(a_runs, scene, 'low_1'):.1f} | {mean(b_runs, scene, 'low_1'):.1f} | "
                     f"{mean(a_runs, scene, 'spikes_50ms'):.1f} | {mean(b_runs, scene, 'spikes_50ms'):.1f} |")
    a_fps, b_fps = mean(a_runs, 'Total', 'avg_fps'), mean(b_runs, 'Total', 'avg_fps')
    a_low, b_low = mean(a_runs, 'Total', 'low_1'), mean(b_runs, 'Total', 'low_1')
    passed = b_fps >= 0.92 * a_fps and b_low >= 0.8 * a_low
    return dict(passed=passed, a_fps=a_fps, b_fps=b_fps, a_low=a_low, b_low=b_low, table='\n'.join(lines))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--a', required=True, help='the installed app (or the one to compare with)')
    ap.add_argument('--b', help='the test app')
    ap.add_argument('--out', required=True)
    ap.add_argument('--runs', type=int, default=2, help='1: A B; 2: A B B A')
    ap.add_argument('--one', action='store_true', help=argparse.SUPPRESS)
    a = ap.parse_args()
    if a.one:
        return run_one(a.a, a.out)
    out = Path(a.out).resolve(); out.mkdir(parents=True, exist_ok=True)
    order = [('A1', a.a), ('B1', a.b)] + ([('B2', a.b), ('A2', a.a)] if a.runs >= 2 else [])
    for label, app in order:
        print(f'benchmark {label}: {app}', flush=True)
        if not one(app, out / label):
            print(f'benchmark {label} failed: see {out / label / "game.log"}'); sys.exit(2)
    r = compare([str(out / l) for l, _ in order if l[0] == 'A'], [str(out / l) for l, _ in order if l[0] == 'B'])
    (out / 'result.json').write_text(json.dumps(r, indent=1) + '\n')
    print(r['table'])
    print(f"route: A {r['a_fps']:.1f} FPS (1% low {r['a_low']:.1f}), B {r['b_fps']:.1f} FPS (1% low {r['b_low']:.1f}): "
          f"{'passed' if r['passed'] else 'B is slower than the noise allows'}")
    sys.exit(0 if r['passed'] else 1)


if __name__ == '__main__':
    main()
