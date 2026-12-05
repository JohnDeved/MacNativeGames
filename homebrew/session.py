"""A scripted Tears of the Kingdom session on a built app, for the homebrew checks (check.py, sync.py): a copy of the
player's profile and shader cache, the newest save loaded (TOTK_AUTOLOAD), commands through the input file
(runtime/input.c: key / down / up / shot / wshot / settings ...), the game's log read as it grows. The player's game
slot is shared (TOTK_GAME_SLOT_DIR), so a game the player starts goes first; the session ignores the window's own
keyboard, mouse and controllers (TOTK_IGNORE_USER_INPUT), so touching the window does not disturb it."""
import os
import re
import shutil
import subprocess
import time
from pathlib import Path

DATA = Path.home() / 'Library/Application Support/MacNativeGames/TOTK'


class Session:
    def __init__(self, app, out, env=None, purpose='homebrew check', controls_dir=None, data=DATA):
        self.out = Path(out).resolve()
        root = Path(app) / 'Contents/Resources/totk'
        shutil.rmtree(self.out, ignore_errors=True)
        self.out.mkdir(parents=True)
        shutil.copytree(data / 'profile', self.out / 'profile', symlinks=True)
        chain = next(p.name for p in (root / 'build/shader-cache').iterdir() if p.name.startswith('rt-'))
        subprocess.run(['cp', '-Rc', str(root / 'build/shader-cache' / chain), str(self.out / 'cache')], check=True)
        controls = Path(controls_dir or self.out)
        controls.mkdir(parents=True, exist_ok=True)
        self.input = self.out / 'input.txt'
        self.input.write_text('')
        self.log = self.out / 'game.log'
        e = dict(os.environ)
        e.pop('TOTK_SURVEY', None)
        e.update(TOTK_PROFILE_DIR=str(self.out / 'profile'), TOTK_SHADER_CACHE=str(self.out / 'cache'),
                 TOTK_GAME_SLOT_DIR=str(data / 'game-slot'), TOTK_ROMFS_PROOF_DIR=str(data),
                 TOTK_SHARED_FONTS='extracted/firmware/shared-fonts', TOTK_INPUT_FILE=str(self.input),
                 TOTK_SHADER_CONTRIB=str(self.out / 'contrib.txt'), TOTK_SLOT_OWNER='homebrew', TOTK_SLOT_PURPOSE=purpose,
                 TOTK_AUTOLOAD='1', TOTK_GPU_ALLOW_SUBMIT='1', TOTK_GPU_WIDEN='1', TOTK_GPU_BLOCKRT='1', TOTK_GPU_MIDCLEAR='1',
                 TOTK_RENDER_RES='1920x1080', TOTK_OUTPUT_RES='1920x1080', TOTK_IGNORE_USER_INPUT='1',
                 TOTK_CONTROLS=str(controls / 'controls.txt'), TOTK_ROMFS_MODS=str(data / 'mods/v143'))
        e.update(env or {})
        version = next(p.name for p in sorted((root / 'rewritten').iterdir()) if p.is_dir())
        self.proc = subprocess.Popen([str(root / 'build/totk-native'), f'rewritten/{version}', 'boot'], cwd=root, env=e,
                                     stdout=open(self.log, 'w'), stderr=subprocess.STDOUT, start_new_session=True)

    def send(self, line, wait=0.0):
        with open(self.input, 'a') as f:
            f.write(line + '\n')
        if wait:
            time.sleep(wait)

    def text(self):
        return self.log.read_text(errors='replace')

    def wait(self, pattern, timeout):
        """The first match of pattern in the log within timeout seconds; None when the game ended or time ran out."""
        rx, end = re.compile(pattern), time.time() + timeout
        while time.time() < end:
            m = rx.search(self.text())
            if m:
                return m
            if self.proc.poll() is not None:
                return None
            time.sleep(1)
        return None

    def loaded(self, settle=45):
        """The save loaded and the world given settle seconds to stream in; False when it never loaded."""
        if not self.wait(r'\[autoload\] load started', 900):
            return False
        time.sleep(settle)
        return True

    def close(self):
        if self.proc.poll() is None:
            self.send('close')
            try:
                self.proc.wait(30)
            except subprocess.TimeoutExpired:
                self.proc.terminate()
                try:
                    self.proc.wait(10)
                except subprocess.TimeoutExpired:
                    self.proc.kill()


def game_running():
    return subprocess.run(['pgrep', '-q', '-f', 'build/totk-native'], check=False).returncode == 0
