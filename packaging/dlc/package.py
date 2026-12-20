"""Build the standalone DLC ZIP from the approved base-game tag's runtime tree."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import zipfile


TAG = 'v0.1.0-beta.3'
RELEASE_COMMIT = 'b8824b6ef3a8b5462770a7c83a7653cb56770740'
PACK = 'character-pack-01'
SOURCE = 'assets/dlc/' + PACK
HERE = Path(__file__).resolve().parent


def git(*args):
    return subprocess.check_output(['git', '--no-pager', *args], cwd=HERE.parents[1])


def package(output):
    if git('rev-parse', TAG + '^{commit}').decode().strip() != RELEASE_COMMIT:
        raise ValueError('The base-game tag no longer points to the tested release commit')
    files = {}
    entries = git('ls-tree', '-rz', TAG, '--', SOURCE).split(b'\0')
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

        add('pack-files.json', json.dumps(checksums, indent=2) + '\n')
        for path, data in sorted(files.items()):
            add(PACK + '/' + path, data)
        for filename in ('README.txt', 'install.bat', 'install-dlc.ps1', 'install-dlc.sh', 'install_dlc.py'):
            add(filename, (HERE / filename).read_bytes())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('release_tag', choices=[TAG])
    parser.add_argument('output_zip', type=Path)
    args = parser.parse_args()
    package(args.output_zip)
