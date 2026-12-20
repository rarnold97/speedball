"""Install the DLC for the current RetroPie user without touching the base game."""
import argparse
import fcntl
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile

PACK = 'character-pack-01'
MARKER = '.speedball-dlc-files.json'
HERE = Path(__file__).resolve().parent


def verify(folder, expected, marker=False):
    if not stat.S_ISDIR(folder.lstat().st_mode):
        raise ValueError('Not an ordinary pack folder: ' + str(folder))
    files = {}
    dirs = set()
    for path in folder.rglob('*'):
        name = path.relative_to(folder).as_posix()
        mode = path.lstat().st_mode
        if stat.S_ISDIR(mode):
            dirs.add(name)
        elif not stat.S_ISREG(mode):
            raise ValueError('Unexpected link or special file: ' + name)
        elif not (marker and name == MARKER):
            files[name] = hashlib.sha256(path.read_bytes()).hexdigest()
    required_dirs = {p.as_posix() for name in expected for p in Path(name).parents if p.parts}
    if 'manifest.json' not in expected or files != expected or dirs != required_dirs:
        raise ValueError('The pack is incomplete, modified, or contains unexpected files.')


def apply(action):
    if os.geteuid() == 0:
        raise ValueError('Run the installer as the player, not with sudo.')
    xdg = Path(os.environ.get('XDG_DATA_HOME') or Path.home() / '.local/share')
    if not xdg.is_absolute():
        raise ValueError('XDG_DATA_HOME must be an absolute path.')
    parent = xdg / 'Speedball' / 'Speedball' / 'dlc'
    for path in (parent.parent.parent, parent.parent, parent):
        if path.is_symlink():
            raise ValueError('Not following a linked Speedball data directory: ' + str(path))
    destination = parent / PACK
    manifest = (HERE / 'pack-files.json').read_bytes()
    expected = json.loads(manifest)
    if action == 'install':
        parent.mkdir(parents=True, exist_ok=True)
    descriptor = os.open(str(parent), os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
    try:
        fcntl.flock(descriptor, fcntl.LOCK_EX | fcntl.LOCK_NB)
        if action == 'install':
            if os.path.lexists(destination):
                raise ValueError('A pack is already installed. Leave it in place or remove it first.')
            source = HERE / PACK
            verify(source, expected)
            with tempfile.TemporaryDirectory(prefix='.speedball-dlc-', dir=str(parent)) as scratch:
                stage = Path(scratch) / PACK
                shutil.copytree(source, stage, symlinks=True)
                verify(stage, expected)
                (stage / MARKER).write_bytes(manifest)
                if os.path.lexists(destination):
                    raise ValueError('A pack appeared during installation. Nothing was overwritten.')
                stage.rename(destination)
        else:
            installed_marker = destination / MARKER
            if destination.is_symlink() or installed_marker.is_symlink() or not installed_marker.is_file() or installed_marker.read_bytes() != manifest:
                raise ValueError('No matching installer-owned pack. Nothing was removed.')
            verify(destination, expected, marker=True)
            shutil.rmtree(destination)
    finally:
        os.close(descriptor)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('action', nargs='?', choices=['install', 'uninstall'])
    action = parser.parse_args().action
    interactive = not action
    dialog = interactive and sys.stdin.isatty() and shutil.which('dialog')
    try:
        if dialog:
            choice = subprocess.run([dialog, '--stdout', '--menu', 'A Nu Perspective', '0', '0', '2',
                                     'install', 'Install', 'uninstall', 'Remove'], stdout=subprocess.PIPE, text=True)
            action = choice.stdout.strip() if choice.returncode == 0 else None
        elif interactive:
            action = {'1': 'install', '2': 'uninstall'}.get(input('1 Install, 2 Remove, Enter to cancel: ').strip())
        if not action:
            return 0
        apply(action)
        message, status = 'Complete. Relaunch Speedball.', 0
    except (OSError, ValueError, EOFError) as error:
        message, status = str(error), 1
    print(message)
    if dialog:
        subprocess.run([dialog, '--msgbox', message, '0', '0'])
    elif interactive and sys.stdin.isatty():
        input('Press Enter to return.')
    return status


if __name__ == '__main__':
    sys.exit(main())
