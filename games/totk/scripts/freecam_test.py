#!/usr/bin/env python3
"""Scripted free-camera test for the MacNativeGames TotK 1.4.3 app.

An agent test session like games/totk/scripts/bench_run.py's (a copy of the player's profile and shader cache, the
shared game slot, TOTK_SLOT_OWNER=claude), but without TOTK_SURVEY, so the free camera owns the camera hook. Keys go
through the input file's fixed script layout (runtime/input.c): 0 toggles the free camera, W/S/A/D the left stick, the
arrow keys the right stick, I = X (rise), Option = ZL (sink), Space = B (fast), H = d-pad right (zoom in),
Return = Plus (leave). It loads the newest save, settles, then turns the free camera on, flies forward, rises, turns,
flies fast, zooms, turns it off, on again and leaves with Plus, with a game-frame screenshot after each step (compare
01 / 02: the same view; 08 / 09: Link's view again, no pause menu after Plus).

  python3 -I freecam_test.py --app "/Applications/Tears of the Kingdom.app" [--out <dir>]
"""
import argparse, os, re, shutil, subprocess, sys, time
from pathlib import Path

DATA = Path.home() / 'Library/Application Support/MacNativeGames/TOTK'
KEY = dict(toggle=29, w=13, s=1, a=0, d=2, up=126, down=125, left=123, right=124, i=34, option=58, space=49, h=4,
           ret=36)


class Session:
    def __init__(self, app, out):
        self.out = out
        self.input, self.log = out / 'input.txt', out / 'game.log'
        shutil.rmtree(out, ignore_errors=True)
        out.mkdir(parents=True)
        root = Path(app) / 'Contents/Resources/totk'
        shutil.copytree(DATA / 'profile', out / 'profile', symlinks=True)   # the player's saves stay untouched
        chain = next(p.name for p in (root / 'build/shader-cache').iterdir() if p.name.startswith('rt-'))
        subprocess.run(['cp', '-Rc', str(root / 'build/shader-cache' / chain), str(out / 'cache')], check=True)
        self.input.write_text('')
        env = dict(os.environ)
        env.update(TOTK_PROFILE_DIR=str(out / 'profile'), TOTK_SHADER_CACHE=str(out / 'cache'),
                   TOTK_GAME_SLOT_DIR=str(DATA / 'game-slot'), TOTK_ROMFS_PROOF_DIR=str(DATA),
                   TOTK_SHARED_FONTS='extracted/firmware/shared-fonts', TOTK_INPUT_FILE=str(self.input),
                   TOTK_SHADER_CONTRIB=str(out / 'contrib.txt'), TOTK_SLOT_OWNER='claude', TOTK_SLOT_PURPOSE='freecam test',
                   TOTK_AUTOLOAD='1', TOTK_GPU_ALLOW_SUBMIT='1', TOTK_GPU_WIDEN='1', TOTK_GPU_BLOCKRT='1',
                   TOTK_GPU_MIDCLEAR='1', TOTK_RENDER_RES='1920x1080', TOTK_OUTPUT_RES='1920x1080')
        env.pop('TOTK_SURVEY', None)
        version = next(p.name for p in sorted((root / 'rewritten').iterdir()) if p.is_dir())
        self.proc = subprocess.Popen([str(root / 'build/totk-native'), f'rewritten/{version}', 'boot'], cwd=root, env=env,
                                     stdout=open(self.log, 'w'), stderr=subprocess.STDOUT)
        self.pos = 0

    def send(self, line):
        with open(self.input, 'a') as f:
            f.write(line + '\n')

    def wait(self, pattern, timeout):
        rx, end = re.compile(pattern), time.time() + timeout
        while time.time() < end:
            if self.proc.poll() is not None:
                return None
            with open(self.log, errors='replace') as f:
                f.seek(self.pos)
                chunk = f.read()
            for line in chunk.splitlines(keepends=True):
                if not line.endswith('\n'):
                    break
                self.pos += len(line.encode(errors='replace'))
                if rx.search(line):
                    return line
            time.sleep(0.2)
        return None

    def key(self, name, ms):
        self.send(f'key {KEY[name]} {ms}')
        time.sleep(ms / 1000 + 0.3)

    def hold(self, names, ms):
        """Several keys down together for ms (e.g. W with Space)."""
        for n in names:
            self.send(f'down {KEY[n]}')
        time.sleep(ms / 1000)
        for n in names:
            self.send(f'up {KEY[n]}')
        time.sleep(0.3)

    def shot(self, name):
        path = self.out / f'{name}.png'
        self.send(f'shot {path}')
        for _ in range(50):
            if path.exists() and path.stat().st_size > 0:
                time.sleep(0.3)
                print(f'  shot {path.name}', flush=True)
                return path
            time.sleep(0.2)
        print(f'  shot {path.name}: MISSING', flush=True)
        return None

    def close(self):
        self.send('close')
        try:
            self.proc.wait(20)
        except subprocess.TimeoutExpired:
            self.proc.terminate()
            try:
                self.proc.wait(10)
            except subprocess.TimeoutExpired:
                self.proc.kill()


def step(ok, what):
    print(('PASS ' if ok else 'FAIL ') + what, flush=True)
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--app', default='/Applications/Tears of the Kingdom.app')
    ap.add_argument('--out', default=str(DATA / 'tests/freecam'))
    ap.add_argument('--settle', type=float, default=45, help='seconds after the load starts before testing')
    args = ap.parse_args()
    s = Session(args.app, Path(args.out).resolve())
    results = []
    try:
        line = s.wait(r'\[freecam\] (ready|not available|off)', 180)
        results.append(step(bool(line and 'ready' in line), f'freecam hook installed: {line.strip() if line else "no [freecam] line"}'))
        if not results[-1]:
            return 1
        line = s.wait(r'\[autoload\] load started', 1800)
        results.append(step(bool(line), 'the newest save loads'))
        if not line:
            return 1
        print(f'waiting {args.settle:.0f} s for the world', flush=True)
        time.sleep(args.settle)
        s.shot('01-game-camera')

        s.key('toggle', 100)
        line = s.wait(r'\[freecam\] on at', 10)
        results.append(step(bool(line), f'key 0 turns it on: {line.strip() if line else "-"}'))
        time.sleep(1)
        s.shot('02-freecam-start')
        line = s.wait(r'\[freecam\] driving', 5)
        print(f'  {line.strip() if line else "no camera count line"}', flush=True)

        s.hold(['w'], 3000)                  # forward ~36 m
        s.shot('03-flew-forward')
        s.hold(['i'], 2500)                  # rise ~30 m
        s.shot('04-rose')
        s.hold(['right'], 1200)              # turn right
        s.shot('05-turned-right')
        s.hold(['w', 'space'], 2000)         # fast forward ~120 m
        s.shot('06-fast-forward')
        s.hold(['h'], 1500)                  # zoom in
        s.shot('07-zoomed-in')

        s.key('toggle', 100)
        line = s.wait(r'\[freecam\] off', 10)
        results.append(step(bool(line), 'key 0 turns it off'))
        time.sleep(1.5)
        s.shot('08-back-to-link')

        s.key('toggle', 100)
        line = s.wait(r'\[freecam\] on at', 10)
        results.append(step(bool(line), f'on again: {line.strip() if line else "-"}'))
        s.hold(['s'], 1500)                  # back up a little
        s.key('ret', 150)                    # Plus leaves
        line = s.wait(r'\[freecam\] Plus: leaving', 10)
        results.append(step(bool(line), 'Plus (Return) leaves it'))
        s.wait(r'\[freecam\] off', 10)
        time.sleep(2)
        s.shot('09-after-plus')              # gameplay, not the pause menu
        s.send('wshot ' + str(s.out / '10-window.png'))
        time.sleep(2)
        crash = s.wait(r'(?i)(host abort|fatal|crash|SIGSEGV|SIGBUS|SIGILL)', 1)
        results.append(step(s.proc.poll() is None and not crash, 'the game still runs, no crash in the log'))
    finally:
        s.close()
        print(f'log: {s.log}', flush=True)
    return 0 if all(results) else 1


if __name__ == '__main__':
    sys.exit(main())
