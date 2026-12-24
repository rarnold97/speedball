"""Release version mapping and verification shared by all packaging jobs."""

import argparse
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import re


STAGES = {
    'dlc': ('a-nu-perspective.zip', 'a-nu-perspective.zip.sha256'),
    'windows-x64': ('windows-x64.exe',),
    'macos-arm64': ('macos-arm64.dmg', 'macos-arm64.pkg'),
    'steamdeck-x86_64': ('steamdeck-x86_64.tar.gz',),
    'ubuntu-amd64': ('ubuntu24.04-amd64.deb',),
    'debian-arm64': ('debian12-arm64.deb',),
    'el9-x86_64': ('el9-x86_64.rpm',),
    'retropie-rpi4-armhf': ('retropie-rpi4-armhf.zip',),
}
VERSION = re.compile(r'v((?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*))(?:-beta\.(0|[1-9][0-9]*))?', re.ASCII)


@dataclass(frozen=True)
class ReleaseVersion:
    tag: str
    numeric: str
    debian: str
    rpm_version: str
    rpm_release: str
    prerelease: bool


def parse_version(tag: str) -> ReleaseVersion:
    parsed = VERSION.fullmatch(tag)
    if parsed is None:
        raise ValueError('Expected vMAJOR.MINOR.PATCH or vMAJOR.MINOR.PATCH-beta.N')
    number, beta = parsed.groups()
    # The Windows fixed-file version fields are unsigned 16-bit integers.
    if any(len(part) > 5 or int(part) > 65535 for part in number.split('.')) or (beta and len(beta) > 9):
        raise ValueError('Version exceeds installer metadata bounds')
    return ReleaseVersion(tag, number, number if beta is None else f'{number}~beta.{beta}', number,
                          '1' if beta is None else f'0.beta.{beta}', beta is not None)


def asset_names(tag: str, stage: str | None = None) -> tuple[str, ...]:
    parse_version(tag)
    suffixes = STAGES[stage] if stage is not None else (s for names in STAGES.values() for s in names)
    return tuple(f'Speedball-{tag}-{suffix}' for suffix in suffixes)


def asset_info(file: Path) -> dict:
    if not file.is_file() or file.is_symlink() or file.stat().st_size == 0:
        raise ValueError(f'Expected a nonempty regular file: {file}')
    with file.open('rb') as stream:
        digest = hashlib.file_digest(stream, 'sha256').hexdigest()
    return {'name': file.name, 'size': file.stat().st_size, 'sha256': digest}


def validate_sha(sha: str) -> None:
    if not re.fullmatch('[0-9a-f]{40}', sha):
        raise ValueError('Expected a full lower-case Git SHA')


def _expected_entries(directory: Path, names) -> None:
    if not directory.is_dir() or directory.is_symlink() or {p.name for p in directory.iterdir()} != set(names):
        raise ValueError(f'Unexpected or missing entries in {directory}')


def _stage_payload(tag: str, sha: str, stage: str, directory: Path) -> dict:
    validate_sha(sha)
    return {'version': tag, 'source_sha': sha, 'stage': stage,
            'assets': [asset_info(directory / name) for name in asset_names(tag, stage)]}


def make_manifest(tag: str, sha: str, stage: str, directory: Path) -> None:
    _expected_entries(directory, asset_names(tag, stage))
    payload = _stage_payload(tag, sha, stage, directory)
    with (directory / 'manifest.json').open('x', encoding='utf-8') as output:
        json.dump(payload, output, indent=2)
        output.write('\n')


def verify(tag: str, sha: str, directory: Path) -> dict[Path, dict]:
    _expected_entries(directory, STAGES)
    verified = {}
    for stage in STAGES:
        folder = directory / stage
        _expected_entries(folder, (*asset_names(tag, stage), 'manifest.json'))
        manifest = folder / 'manifest.json'
        if not manifest.is_file() or manifest.is_symlink() or manifest.stat().st_size > 8192:
            raise ValueError(f'Invalid manifest file: {manifest}')
        expected = _stage_payload(tag, sha, stage, folder)
        if json.loads(manifest.read_text(encoding='utf-8')) != expected:
            raise ValueError(f'Manifest mismatch: {manifest}')
        for item in expected['assets']:
            verified[folder / item['name']] = item
    return verified


def checksums(verified: dict[Path, dict]) -> str:
    return ''.join(f"{item['sha256']}  {item['name']}\n" for item in sorted(verified.values(), key=lambda row: row['name']))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    version = commands.add_parser('version')
    version.add_argument('--version', required=True)
    version.add_argument('--field', choices=ReleaseVersion.__dataclass_fields__, default='tag')
    names = commands.add_parser('names')
    names.add_argument('--version', required=True)
    names.add_argument('--stage', choices=STAGES, required=True)
    for name in ('manifest', 'verify'):
        sub = commands.add_parser(name)
        sub.add_argument('--version', required=True)
        sub.add_argument('--sha', required=True)
        sub.add_argument('--directory', type=Path, required=True)
        if name == 'manifest':
            sub.add_argument('--stage', choices=STAGES, required=True)
    args = parser.parse_args()
    try:
        if args.command == 'version':
            print(getattr(parse_version(args.version), args.field))
        elif args.command == 'names':
            print(*asset_names(args.version, args.stage), sep='\n')
        elif args.command == 'manifest':
            make_manifest(args.version, args.sha, args.stage, args.directory)
        else:
            print(checksums(verify(args.version, args.sha, args.directory)), end='')
    except (OSError, ValueError) as exc:
        parser.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
