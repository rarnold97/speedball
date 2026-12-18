"""Package a trusted, staged CMake install for offline RetroPie installation."""
import argparse
import filecmp
import gzip
import hashlib
from pathlib import Path
import shutil
import stat
import tarfile
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
BASE_MUSIC = HERE.parents[1] / 'soundtrack/music'


def zip_entry(name):
    entry = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
    entry.create_system = 3  # Unix mode in the upper 16 bits.
    entry.external_attr = (stat.S_IFREG | 0o644) << 16
    return entry


def package(game, output):
    if game.is_symlink() or not game.is_dir() or game.resolve() in output.resolve().parents:
        raise ValueError('Expected a game directory separate from the output ZIP')
    binary = game / 'speedball'
    if not binary.is_file() or not binary.stat().st_mode & 0o111:
        raise ValueError('Missing executable speedball')
    symbols = game / 'kmsdrm-symbols.txt'
    if not symbols.is_file() or not symbols.stat().st_size:
        raise ValueError('Missing KMSDRM symbol list from the SDL build')
    with tempfile.TemporaryDirectory(dir=output.parent) as work:
        payload = Path(work) / 'speedball.tar.gz'
        with payload.open('wb') as raw, \
                gzip.GzipFile(filename='', mode='wb', fileobj=raw, mtime=0, compresslevel=9) as compressed, \
                tarfile.open(fileobj=compressed, mode='w') as tar:
            for file in sorted(game.rglob('*')):
                name = file.relative_to(game)
                if file.is_symlink() or name.parts[0] in {'dlc', '.speedball-install.json'}:
                    raise ValueError('Not a release input: ' + str(name))
                if file.is_dir():
                    continue
                if not file.is_file():
                    raise ValueError('Not a regular file: ' + str(name))
                if name.parts[:2] == ('audio', 'music'):
                    base = BASE_MUSIC.joinpath(*name.parts[2:])
                    if not base.is_file() or not filecmp.cmp(file, base, shallow=False):
                        raise ValueError('Not base soundtrack content: ' + str(name))
                member = tarfile.TarInfo(name.as_posix())
                member.mode = 0o755 if file.stat().st_mode & 0o111 else 0o644
                member.size = file.stat().st_size
                with file.open('rb') as source:
                    tar.addfile(member, source)
        digest = hashlib.sha256()
        with payload.open('rb') as source:
            for block in iter(lambda: source.read(1024 * 1024), b''):
                digest.update(block)
        script = (HERE / 'install.sh.in').read_text(encoding='utf-8')
        for marker, value in [('@INSTALLER_PY@', (HERE / 'installer.py').read_text(encoding='utf-8')),
                              ('@LAUNCHER@', (HERE / 'Speedball.sh').read_text(encoding='utf-8')),
                              ('@PAYLOAD_SHA256@', digest.hexdigest())]:
            if script.count(marker) != 1:
                raise ValueError('Invalid installer template: ' + marker)
            script = script.replace(marker, value)
        archive = Path(work) / 'release.zip'
        with zipfile.ZipFile(archive, 'w') as release:
            release.writestr(zip_entry('install.sh'), script)
            for file in (payload, HERE / 'README.txt'):
                entry = zip_entry(file.name)
                entry.file_size = file.stat().st_size
                with file.open('rb') as source, release.open(entry, 'w') as dest:
                    shutil.copyfileobj(source, dest)
        archive.replace(output)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('game_dir', type=Path)
    parser.add_argument('output_zip', type=Path)
    args = parser.parse_args()
    try:
        package(args.game_dir, args.output_zip)
    except (ValueError, OSError) as exc:
        parser.exit(1, 'Packaging failed: ' + str(exc) + '\n')
