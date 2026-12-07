#!/usr/bin/env python3
"""check.py: the homebrew mods on a built Tears of the Kingdom 1.4.3 app, in a scripted session (session.py).

    python3.14 homebrew/check.py --app "<Tears of the Kingdom.app>" --out <folder> [--off cart_surf,korok_map]

Loads the newest save, then: the HUD; the map, zoomed in twice and moved to the left (Koroks, found ones checked); the
free camera on, a climb and a fast flight, a look down, off again; the settings panel on its Homebrew page. Checks the
log: every mod's line at start, the homebrew summary, the free camera taking and letting go of the gameplay camera, no
failure line. --off starts with those mods switched off (homebrew-mods.txt), to check that they then keep the game's
own behaviour (a switched-off free camera does not start). Screenshots 01..06 stay in the folder for a look; the
result is result.json there too. Exit status 0 when every check passed."""
import argparse
import json
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from session import DATA, Session, game_running

REPO = Path(__file__).resolve().parents[1]
MODS = ['freecam', 'freecam_map', 'freecam_world', 'cart_surf', 'korok_map', 'korok_minimap', 'ps_prompts', 'bow_trigger']
STARTUP = {   # the line each code patch prints when it is in the session (homebrew_mods.h, freecam.h); also the probe's
    'freecam': r'\[freecam\] ready: camera hook',
    'freecam_map': r'\[freecam\] the minimap follows the free camera',
    'freecam_world': r'\[freecam\] the world loads around the free camera',
    'cart_surf': r'1\.4\.3 cart surfing: no shield wear',
    'korok_map': r'1\.4\.3 Korok map: every Korok on the map',
    'korok_minimap': r'1\.4\.3 Korok map: on the minimap too',
    'bow_trigger': r"\[homebrew\] bow trigger: the DualSense's R2 bowstring builds up",
}
PS_PROMPTS = r"\[homebrew\] PlayStation prompts: the icon mod's own buttons"
FAILURE = r'(?m)^\[totk\] FAIL|fatal error|Assertion failed|\[homebrew\] .*: (no room|patch area tail at)'


def homebrew_page():
    """SETTINGS_PAGE_HOMEBREW's number (shared/runtime/settings_panel.h), for the input file's "settings <page>"."""
    text = (REPO / 'shared/runtime/settings_panel.h').read_text()
    pages = re.search(r'enum \{ (SETTINGS_PAGE_DISPLAY[^}]*)\}', text).group(1)
    names = [p.strip() for p in pages.split(',')]
    return names.index('SETTINGS_PAGE_HOMEBREW')


def run(app, out, off=()):
    out = Path(out).resolve()
    controls = out.parent / (out.name + '-settings')
    controls.mkdir(parents=True, exist_ok=True)
    (controls / 'homebrew-mods.txt').write_text(('+'.join(off) if off else 'none') + '\n')
    s = Session(app, out, purpose='homebrew mod check', controls_dir=controls)
    checks, shots = {}, []
    try:
        checks['save loaded'] = s.loaded()
        if checks['save loaded']:
            def shot(name, wait=2.0):
                path = out / f'{name}.png'; s.send(f'shot {path}', wait); shots.append(path)
            shot('01-hud')
            s.send('key 48 150', 4); shot('02-map')                                       # the map
            s.send('key 126 1500', 3); s.send('key 126 1200', 3); s.send('key 0 4000', 6)  # zoomed in, moved left
            shot('03-koroks')
            s.send('key 48 150', 4)                                                       # map closed
            s.send('key 29 100', 1.5); s.send('key 126 300', 1)                           # free camera on, look up
            s.send('down 13'); s.send('down 49', 8); s.send('up 13'); s.send('up 49', 1)  # forward and up
            s.send('key 125 1000', 12); shot('04-flying')                                # look down
            s.send('key 29 100', 10); shot('05-back')                                    # back to Link
            s.send(f'settings {homebrew_page()}', 3)
            path = out / '06-homebrew-page.png'; s.send(f'wshot {path}', 3); shots.append(path)
            s.send('settings -1', 1)
    finally:
        s.close()
        time.sleep(2)
    log = s.text()
    for mod in STARTUP:
        checks[f'{mod} installed'] = bool(re.search(STARTUP[mod], log))
    # The PlayStation prompts need a button icon mod (a font) in the mods folder; without one they are left out of the count.
    icon_mod = (DATA / 'mods/v143/Font/Font.Nin_NX_NVN.bfarc.zs').is_file()
    if icon_mod:
        checks['ps_prompts installed'] = bool(re.search(PS_PROMPTS, log))
    m = re.search(r'\[homebrew\] (\d+) of (\d+) mods in this session, (\d+) switched on', log)
    expected = [mod for mod in MODS if mod != 'ps_prompts' or icon_mod]
    checks['homebrew summary'] = bool(m) and int(m.group(1)) == int(m.group(2)) == len(expected) and \
        int(m.group(3)) == len([mod for mod in expected if mod not in off])
    if 'freecam' in off:
        checks['free camera stays off'] = "switched off on the settings panel's Homebrew page" in log and '[freecam] on at' not in log
    else:
        checks['free camera on'] = '[freecam] on at' in log
        checks['free camera drives the camera'] = 'driving the gameplay camera' in log
        checks['free camera off'] = bool(re.search(r'(?m)^\[freecam\] off\b', log))
    checks['no failure line'] = not re.search(FAILURE, log)
    checks['screenshots'] = all(p.is_file() and p.stat().st_size > 10000 for p in shots) if shots else False
    result = dict(app=str(app), off=list(off), passed=all(checks.values()), checks=checks, screenshots=[str(p) for p in shots])
    (out / 'result.json').write_text(json.dumps(result, indent=1) + '\n')
    return result


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--app', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--off', default='', help='mods switched off at start, comma-separated: ' + ', '.join(MODS))
    a = ap.parse_args()
    off = [m for m in a.off.split(',') if m]
    for m in off:
        if m not in MODS:
            raise SystemExit(f'--off: no mod {m} (one of {", ".join(MODS)})')
    if game_running():
        raise SystemExit('a game is running: close it first (the check needs the game slot)')
    r = run(a.app, a.out, off)
    for k, v in r['checks'].items():
        print(f"{'ok  ' if v else 'FAIL'} {k}")
    print('passed' if r['passed'] else 'FAILED', '-', Path(a.out) / 'result.json')
    sys.exit(0 if r['passed'] else 1)


if __name__ == '__main__':
    main()
