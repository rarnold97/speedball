"""Publish only checksum-verified assets from manually dispatched default-branch runs."""

import argparse
import json
import os
from pathlib import Path
import subprocess

from release_assets import asset_info, asset_names, checksums, parse_version, validate_sha, verify


def validate_context(event: str, ref: str, default_branch: str, sha: str, version: str) -> None:
    if event != 'workflow_dispatch' or not default_branch or ref != f'refs/heads/{default_branch}':
        raise ValueError('Release requires manual dispatch from the default branch')
    validate_sha(sha)
    parse_version(version)


def validate_existing(sha: str, release: dict | None, tag_sha: str | None) -> int | None:
    if tag_sha is not None and (release is None or tag_sha != sha):
        raise ValueError('Version already has a tag outside this release draft')
    if release is None:
        return None
    if not release['draft'] or release['target_commitish'] != sha:
        raise ValueError('Version is already published or its draft belongs to another source commit')
    return release['id']


def validate_remote_assets(uploaded: list, verified: dict) -> set[str]:
    seen = set()
    for item in uploaded:
        name = item['name']
        if name in seen or name not in verified:
            raise ValueError(f'Unexpected asset in release draft: {name}')
        expected = verified[name]
        if (item['state'] != 'uploaded' or item['size'] != expected['size'] or
                item.get('digest') != 'sha256:' + expected['sha256']):
            raise ValueError(f'Existing upload does not match verified file: {name}')
        seen.add(name)
    return seen


def gh_api(endpoint: str, *, fields: dict | None = None, method: str = 'GET',
           missing_ok: bool = False, paginate: bool = False):
    command = ['gh', 'api', '--method', method, endpoint]
    if fields is not None:
        command.extend(['--input', '-'])
    if paginate:
        command.extend(['--paginate', '--slurp'])
    response = subprocess.run(command, input=json.dumps(fields) if fields is not None else None,
                              text=True, capture_output=True, check=False)
    if response.returncode:
        if missing_ok and '(HTTP 404)' in response.stderr:
            return None
        raise ValueError(response.stderr.strip() or f'{method} {endpoint} failed')
    data = json.loads(response.stdout)
    return [item for page in data for item in page] if paginate else data


def publish(repo: str, sha: str, tag: str, directory: Path) -> None:
    verified = verify(tag, sha, directory)
    sum_file = directory.parent / 'SHA256SUMS'
    sum_file.write_text(checksums(verified), encoding='ascii', newline='\n')
    verified[sum_file] = asset_info(sum_file)
    by_name = {value['name']: value for value in verified.values()}
    api = f'repos/{repo}'

    def tag_target():
        ref = gh_api(f'{api}/git/ref/tags/{tag}', missing_ok=True)
        if ref is None:
            return None
        if ref['object']['type'] != 'commit':
            raise ValueError('Existing tag was not created as a lightweight release tag')
        return ref['object']['sha']

    releases = gh_api(f'{api}/releases?per_page=100', paginate=True)
    matches = [release for release in releases if release['tag_name'] == tag]
    if len(matches) > 1:
        raise ValueError('Multiple releases already use this version')
    ident = validate_existing(sha, matches[0] if matches else None, tag_target())
    if ident is None:
        pi_zip, = asset_names(tag, 'retropie-rpi4-armhf')
        deck_archive, = asset_names(tag, 'steamdeck-x86_64')
        notes = (
            f'Built and installer-smoke-tested from `{sha}`. Verify downloads with `SHA256SUMS`.\n\n'
            f'- Optional A Nu Perspective characters and soundtrack: extract `Speedball-{tag}-a-nu-perspective.zip` '
            'and follow its README. On Steam Deck run `bash install-dlc.sh install` in Desktop Mode.\n'
            '- Windows 10/11 x64: NSIS `.exe` (smoke-tested on hosted Windows, not a clean Windows 10/11 VM).\n'
            '- macOS 15+ Apple Silicon: drag the `.app` from the `.dmg` into Applications, or use the `.pkg`.\n'
            '  The macOS installers are not Developer ID signed or notarized.\n'
            f'- Steam Deck (native Linux, hardware testing pending) — extract `{deck_archive}` in Desktop Mode, '
            'run `bash install.sh` in the extracted Speedball folder, then add Speedball as a Non-Steam Game.\n'
            '- Ubuntu 24.04 amd64 and Debian 12 arm64: `sudo apt install ./FILE.deb`.\n'
            '- Enterprise Linux 9 x86_64: `sudo dnf install ./FILE.rpm` (tested on Rocky Linux 9).\n'
            '- Linux desktop packages use X11/XWayland and ALSA. Physical controllers require separate testing.\n'
            f'- Raspberry Pi 4 with RetroPie 4.8 (32-bit Raspbian Buster): extract `{pi_zip}` to a USB drive '
            'and read `README.txt` before installing. Hardware validation pending.\n'
        )
        draft = gh_api(f'{api}/releases', fields={'tag_name': tag, 'target_commitish': sha,
                      'name': f'Speedball {tag}', 'body': notes, 'draft': True,
                      'prerelease': parse_version(tag).prerelease}, method='POST')
        ident = draft['id']
    endpoint = f'{api}/releases/{ident}'
    present = validate_remote_assets(gh_api(f'{endpoint}/assets?per_page=100', paginate=True), by_name)
    missing = [str(path) for path in verified if path.name not in present]
    if missing:
        subprocess.run(['gh', 'release', 'upload', tag, '--repo', repo, *missing], check=True)
    present = validate_remote_assets(gh_api(f'{endpoint}/assets?per_page=100', paginate=True), by_name)
    if present != set(by_name):
        raise ValueError('Draft installer set is incomplete; leaving it unpublished')
    if tag_target() is None:
        gh_api(f'{api}/git/refs', fields={'ref': f'refs/tags/{tag}', 'sha': sha}, method='POST')
    if tag_target() != sha:
        raise ValueError('Release tag did not resolve to the tested source commit')
    released = gh_api(endpoint, fields={'draft': False}, method='PATCH')
    if released['draft']:
        raise ValueError('Release did not publish')
    print(released['html_url'])


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('operation', choices=('check', 'publish'))
    parser.add_argument('--version', required=True)
    parser.add_argument('--default-branch', required=True)
    parser.add_argument('--directory', type=Path)
    args = parser.parse_args()
    try:
        sha = os.environ['GITHUB_SHA']
        validate_context(os.environ['GITHUB_EVENT_NAME'], os.environ['GITHUB_REF'], args.default_branch, sha, args.version)
        if args.operation == 'publish':
            if args.directory is None:
                parser.error('--directory is required for publication')
            publish(os.environ['GITHUB_REPOSITORY'], sha, args.version, args.directory)
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
