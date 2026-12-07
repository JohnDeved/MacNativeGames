#!/usr/bin/env python3
"""sync.py: bring this fork up to date with upstream and the installed app with it, the homebrew mods kept.

    python3.14 homebrew/sync.py [--bench] [--full] [--no-install] [--no-push] [--force | --no-upstream]

  1. checks: the checkout clean and on main, no game running;
  2. fetches upstream (origin) and merges origin/main into a branch homebrew-sync made from main; a conflict stops
     here (the merge is undone, main untouched) with the files to resolve; --no-upstream leaves upstream out (main
     as it is: a homebrew change installed while upstream's commits wait);
  3. builds the 1.4.3 runtime (make binary-v143, -Werror);
  4. a test copy of the installed app (an APFS clone, --test-app) gets the new runtime (update_runtime.py), and the
     loader probe must show every homebrew mod in place and no failure;
  5. check.py runs the mods in a session on the test copy (--full: a second run with them switched off);
  6. --bench: bench.py, the installed app against the test copy (A B B A), must not be slower than its noise;
  7. backups of the app and the game data folder (APFS clones in --backups, the last three kept), main fast-forwarded
     to the merge, update_runtime.py on the installed app, its probe checked again and its game binary compared with
     the tested one; --no-install stops before this step;
  8. main pushed to the fork (the remote named fork), unless --no-push.
Any failure stops the run where it is: before step 7 nothing of main or the installed app has changed. Close the game
first; the sessions use its game slot. Takes 15 to 30 minutes (45 with --bench)."""
import argparse
import datetime
import hashlib
import json
import plistlib
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[0]
sys.path.insert(0, str(HERE))
from session import DATA, game_running
import check

APP = Path('/Applications/Tears of the Kingdom.app')
BRANCH = 'homebrew-sync'


def say(text):
    print(f'[sync] {text}', flush=True)


def git(*args, check_ok=True, capture=True):
    r = subprocess.run(['git', '-C', str(REPO), *args], capture_output=capture, text=True)
    if check_ok and r.returncode:
        raise SystemExit(f'[sync] git {" ".join(args)} failed:\n{(r.stdout or "") + (r.stderr or "")}')
    return (r.stdout or '').strip()


def stop(text, code=1):
    say(text)
    sys.exit(code)


def recorded(app, key, default=None):
    try:
        return plistlib.loads((Path(app) / 'Contents/Info.plist').read_bytes()).get(key) or default
    except (OSError, ValueError):
        return default


def update_runtime(app, work, log):
    python = recorded(APP, 'MNGBuildPython', sys.executable)
    with open(log, 'w') as f:
        r = subprocess.run([python, str(REPO / 'update_runtime.py'), str(app), '--work', str(work)], cwd=REPO,
                           stdout=f, stderr=subprocess.STDOUT)
    return r.returncode == 0


def probe_problems(work):
    """What the loader probe of the last update says against the homebrew mods: missing start lines, failures."""
    path = Path(work) / 'logs/runtime-probe.log'
    if not path.is_file():
        return [f'no probe log at {path}']
    text = path.read_text(errors='replace')
    problems = [f'{mod}: no start line' for mod, rx in check.STARTUP.items() if not re.search(rx, text)]
    if re.search(check.FAILURE, text):
        problems.append('a failure line: ' + re.search(check.FAILURE + r'.*', text).group(0)[:200])
    m = re.search(r'\[homebrew\] (\d+) of (\d+) mods in this session', text)
    if not m or m.group(1) != m.group(2):
        problems.append('the homebrew summary does not have every mod in the session')
    return problems


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def binary(app):
    return Path(app) / 'Contents/Resources/totk/build/totk-native'


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--app', type=Path, default=APP)
    ap.add_argument('--test-app', type=Path, default=Path.home() / 'Developer/TOTK-next/Tears of the Kingdom.app')
    ap.add_argument('--backups', type=Path, default=Path.home() / 'Developer/TOTK-backups')
    ap.add_argument('--work', type=Path, help='the work folder (default: the one the app records)')
    ap.add_argument('--runs', type=Path, default=Path.home() / 'Developer/TOTK-sync-runs', help='logs and screenshots')
    ap.add_argument('--bench', action='store_true', help='benchmark the test copy against the installed app')
    ap.add_argument('--full', action='store_true', help='also check the mods switched off')
    ap.add_argument('--no-install', action='store_true')
    ap.add_argument('--no-push', action='store_true')
    ap.add_argument('--force', action='store_true', help='run the checks and the install even when upstream has nothing new')
    ap.add_argument('--no-upstream', action='store_true',
                    help='leave upstream out: check, install and push main as it is (a homebrew change while upstream waits)')
    a = ap.parse_args()
    work = a.work or Path(recorded(a.app, 'MNGWorkFolder', Path.home() / 'Developer/TOTK_build'))
    run = a.runs / datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
    run.mkdir(parents=True)
    say(f'run folder {run}')

    # 1. checks
    if game_running():
        stop('a game is running: close it first (the checks need the game slot)')
    if git('rev-parse', '--abbrev-ref', 'HEAD') != 'main':
        stop('the checkout is not on main')
    if git('status', '--porcelain', '--untracked-files=no'):
        stop('the checkout has uncommitted changes: commit or stash them first')
    if not a.test_app.name.endswith('.app') or a.test_app.resolve() == a.app.resolve():
        stop('--test-app must be its own .app, not the installed one')

    # 2. upstream merged on a branch of its own
    say('fetching upstream')
    git('fetch', '-q', 'origin')
    waiting = int(git('rev-list', '--count', 'HEAD..origin/main'))
    new = 0 if a.no_upstream else waiting
    if not new and not a.force and not a.no_upstream:
        stop('up to date with upstream: nothing to do (--force runs the checks anyway)', 0)
    say(f'{new} upstream commits; merging them on {BRANCH}' if new else
        f'upstream left out (--no-upstream; {waiting} commits wait): checking main as it is on {BRANCH}' if a.no_upstream else
        f'nothing new upstream (--force): checking main as it is on {BRANCH}')
    git('checkout', '-q', '-B', BRANCH, 'main')
    merge = subprocess.run(['git', '-C', str(REPO), 'merge', '--no-edit', 'origin/main'], capture_output=True, text=True) \
        if new else subprocess.CompletedProcess([], 0)
    if merge.returncode:
        files = git('diff', '--name-only', '--diff-filter=U', check_ok=False)
        git('merge', '--abort', check_ok=False); git('checkout', '-q', 'main'); git('branch', '-D', BRANCH, check_ok=False)
        stop('the merge has conflicts in:\n  ' + '\n  '.join(files.split()) +
             '\nmain and the app are unchanged. Merge origin/main into main by hand (the homebrew lines in those files are '
             'marked "homebrew"), commit, and run this again.', 2)
    head = git('rev-parse', '--short', 'HEAD')

    # 3. build
    say('building the 1.4.3 runtime (make binary-v143)')
    venv, made_link = REPO / 'games/totk/.venv', False
    if not venv.exists() and (work / 'totk/.venv').exists():
        venv.symlink_to(work / 'totk/.venv'); made_link = True
    try:
        with open(run / 'build.log', 'w') as f:
            built = subprocess.run(['make', 'binary-v143'], cwd=REPO / 'games/totk', stdout=f, stderr=subprocess.STDOUT).returncode == 0
    finally:
        if made_link:
            venv.unlink()
    if not built:
        git('checkout', '-q', 'main')
        stop(f'the build failed ({run / "build.log"}); the merge stays on {BRANCH} to look at, main and the app are unchanged')

    # 4. test copy
    say(f'test copy: {a.test_app}')
    if a.test_app.exists():
        shutil.rmtree(a.test_app)
    a.test_app.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(['cp', '-Rc', str(a.app), str(a.test_app)], check=True)
    say('updating the test copy (update_runtime.py)')
    if not update_runtime(a.test_app, work, run / 'update-test.log'):
        git('checkout', '-q', 'main')
        stop(f'the test copy\'s update failed ({run / "update-test.log"}); main and the app are unchanged')
    problems = probe_problems(work)
    if problems:
        git('checkout', '-q', 'main')
        stop('the new runtime\'s probe: ' + '; '.join(problems) + f' ({work / "logs/runtime-probe.log"})')

    # 5. the mods in a session
    say('checking the mods in a session on the test copy (about 3 minutes)')
    results = [check.run(a.test_app, run / 'check-on')]
    if a.full:
        say('checking them switched off')
        results.append(check.run(a.test_app, run / 'check-off', off=check.MODS))
    for r in results:
        for k, v in r['checks'].items():
            if not v:
                say(f'check failed: {k} ({"switched off" if r["off"] else "switched on"})')
    if not all(r['passed'] for r in results):
        git('checkout', '-q', 'main')
        stop(f'the mod check failed (screenshots and result.json in {run}); main and the app are unchanged')

    # 6. benchmark
    if a.bench:
        say('benchmark: the installed app against the test copy (A B B A, about 25 minutes)')
        if subprocess.run([sys.executable, str(HERE / 'bench.py'), '--a', str(a.app), '--b', str(a.test_app),
                           '--out', str(run / 'bench')]).returncode:
            git('checkout', '-q', 'main')
            stop(f'the benchmark did not pass ({run / "bench"}); main and the app are unchanged')

    if a.no_install:
        git('checkout', '-q', 'main')
        stop(f'checks passed; --no-install: the merge waits on {BRANCH} (git merge --ff-only {BRANCH} on main to take it)', 0)

    # 7. install
    stamp = datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
    backup = a.backups / f'sync-{stamp}'
    backup.mkdir(parents=True)
    say(f'backups: {backup}')
    subprocess.run(['cp', '-Rc', str(a.app), str(backup / a.app.name)], check=True)
    subprocess.run(['cp', '-Rc', str(DATA), str(backup / 'TOTK-data')], check=True)
    (backup / 'commit.txt').write_text(git('rev-parse', 'main') + '\n')
    for old in sorted(a.backups.glob('sync-*'))[:-3]:
        say(f'removing the old backup {old.name}')
        shutil.rmtree(old)
    git('checkout', '-q', 'main')
    git('merge', '-q', '--ff-only', BRANCH)
    git('branch', '-q', '-d', BRANCH)
    say('updating the installed app (update_runtime.py)')
    if not update_runtime(a.app, work, run / 'update-app.log'):
        stop(f'the installed app\'s update failed ({run / "update-app.log"}); update_runtime.py put the old one back if it '
             f'had already replaced it; the backup is {backup}')
    problems = probe_problems(work)
    if problems:
        stop('the installed app\'s probe: ' + '; '.join(problems) + f'. Backup: {backup}')
    if sha256(binary(a.app)) != sha256(binary(a.test_app)):
        stop(f'the installed game binary is not the tested one: run check.py on {a.app} before playing. Backup: {backup}')
    say(f'installed: {a.app} runs {head}, the binary the checks ran')

    # 8. push
    if not a.no_push:
        say('pushing main to the fork')
        git('push', '-q', 'fork', 'main')
    say('done. To go back: move the app aside and copy ' + str(backup / a.app.name) + ' to /Applications (cp -Rc)')
    (run / 'summary.json').write_text(json.dumps(dict(commit=head, upstream_commits=new, backup=str(backup)), indent=1) + '\n')


if __name__ == '__main__':
    main()
