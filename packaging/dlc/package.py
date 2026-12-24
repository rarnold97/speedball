"""Build the standalone DLC ZIP from the release checkout's runtime tree."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import zipfile


PACK = 'character-pack-01'
SOURCE = 'assets/dlc/' + PACK
HERE = Path(__file__).resolve().parent


def git(*args):
    return subprocess.check_output(['git', '--no-pager', *args], cwd=HERE.parents[1])


def package(output):
    files = {}
    entries = git('ls-tree', '-rz', 'HEAD', '--', SOURCE).split(b'\0')
    for entry in filter(None, entries):
        metadata, path = entry.decode('utf-8').split('\t', 1)
        mode, kind, blob = metadata.split()
        relative = path[len(SOURCE) + 1:]
        allowed = (relative in ('manifest.json', 'audio/sfx/fred-goal.wav') or
                   relative.startswith(('dialogue/', 'sprites/', 'title-screen/')) and
                   relative.endswith(('.json', '.png')))
        if mode != '100644' or kind != 'blob' or not allowed:
            raise ValueError('Unexpected tagged DLC asset: ' + path)
        files[relative] = git('cat-file', 'blob', blob)
    if 'manifest.json' not in files or json.loads(files['manifest.json'])['id'] != PACK:
        raise ValueError('Missing tagged A Nu Perspective manifest')
    checksums = {path: hashlib.sha256(data).hexdigest() for path, data in sorted(files.items())}
    output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output, 'x', compression=zipfile.ZIP_DEFLATED) as archive:
        def add(path, data):
            entry = zipfile.ZipInfo(path)
            entry.external_attr = 0o100644 << 16
            entry.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(entry, data)

        music = HERE.parents[1] / 'dlc/a-nu-perspective/audio/music'
        tracks = sorted(p for p in music.iterdir() if p.suffix.lower() == '.mp3')
        if len(tracks) != 70:
            raise ValueError('Expected 70 A Nu Perspective soundtrack files')
        for track in tracks:
            path = 'audio/music/' + track.name
            data = track.read_bytes()
            checksums[path] = hashlib.sha256(data).hexdigest()
            archive.writestr(zipfile.ZipInfo(PACK + '/' + path), data)
        add('pack-files.json', json.dumps(checksums, indent=2, sort_keys=True) + '\n')
        for path, data in sorted(files.items()):
            add(PACK + '/' + path, data)
        for filename in ('README.txt', 'install.bat', 'install-dlc.ps1', 'install-dlc.sh', 'install_dlc.py'):
            add(filename, (HERE / filename).read_bytes())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output_zip', type=Path)
    args = parser.parse_args()
    package(args.output_zip)
