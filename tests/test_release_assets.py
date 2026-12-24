import hashlib
from pathlib import Path
import subprocess
import tempfile
import sys
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "packaging"))
import release_assets as assets
import release_publish as publisher


class ReleaseAssetsTest(unittest.TestCase):
    def test_linux_packager_can_query_the_stage_filename(self):
        result = subprocess.run([sys.executable, assets.__file__, 'names', '--version',
                                 'v1.2.3-beta.4', '--stage', 'debian-arm64'],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.splitlines(), ['Speedball-v1.2.3-beta.4-debian12-arm64.deb'])

    def test_steam_deck_archive_for_stable_and_beta(self):
        for tag in ('v1.2.3', 'v1.2.3-beta.4'):
            with self.subTest(tag=tag):
                name = f'Speedball-{tag}-steamdeck-x86_64.tar.gz'
                self.assertIn(name, assets.asset_names(tag))
                self.assertEqual(assets.asset_names(tag, 'steamdeck-x86_64'), (name,))

    def test_versions(self):
        self.assertEqual(assets.parse_version('v1.2.3').debian, '1.2.3')
        self.assertEqual(assets.parse_version('v1.2.3-beta.4').debian, '1.2.3~beta.4')
        self.assertEqual(assets.parse_version('v1.2.3-beta.4').rpm_release, '0.beta.4')
        for invalid in ['beta.1', 'v01.2.3', 'v1.2.3;echo', 'v1.2.3-beta.04', 'v1.2.3\n']:
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                assets.parse_version(invalid)

    def test_retropie_zip_names(self):
        for tag in ('v1.2.3', 'v1.2.3-beta.4'):
            with self.subTest(tag=tag):
                name = f'Speedball-{tag}-retropie-rpi4-armhf.zip'
                self.assertIn(name, assets.asset_names(tag))
                self.assertEqual(assets.asset_names(tag, 'retropie-rpi4-armhf'), (name,))

    def make_candidates(self, root, tag, sha):
        candidates = {
            'windows-x64': ('windows-x64.exe',), 'macos-arm64': ('macos-arm64.dmg', 'macos-arm64.pkg'),
            'ubuntu-amd64': ('ubuntu24.04-amd64.deb',), 'debian-arm64': ('debian12-arm64.deb',),
            'dlc': ('a-nu-perspective.zip', 'a-nu-perspective.zip.sha256'),
            'steamdeck-x86_64': ('steamdeck-x86_64.tar.gz',),
            'el9-x86_64': ('el9-x86_64.rpm',), 'retropie-rpi4-armhf': ('retropie-rpi4-armhf.zip',),
        }
        for stage, suffixes in candidates.items():
            folder = root / stage
            folder.mkdir()
            for suffix in suffixes:
                (folder / f'Speedball-{tag}-{suffix}').write_bytes(suffix.encode())
            assets.make_manifest(tag, sha, stage, folder)

    def test_all_platforms_and_dlc_are_required_for_stable_and_beta(self):
        for tag in ('v1.2.3', 'v1.2.3-beta.4'):
            with self.subTest(tag=tag), tempfile.TemporaryDirectory() as temp:
                root, sha = Path(temp), 'a' * 40
                self.make_candidates(root, tag, sha)
                verified = assets.verify(tag, sha, root)
                self.assertEqual(len({path.parent for path in verified}), 8)
                self.assertEqual(len(verified), 10)
                lines = assets.checksums(verified).splitlines()
                self.assertEqual(len(lines), 10)
                self.assertIn(f'Speedball-{tag}-a-nu-perspective.zip', assets.asset_names(tag, 'dlc'))
                deck = hashlib.sha256(b'steamdeck-x86_64.tar.gz').hexdigest()
                self.assertIn(f'{deck}  Speedball-{tag}-steamdeck-x86_64.tar.gz', lines)
                digest = hashlib.sha256(b'retropie-rpi4-armhf.zip').hexdigest()
                self.assertIn(f'{digest}  Speedball-{tag}-retropie-rpi4-armhf.zip', lines)

    def test_draft_notes_distinguish_retropie_from_desktop_linux(self):
        for tag in ('v1.2.3', 'v1.2.3-beta.4'):
            with self.subTest(tag=tag), tempfile.TemporaryDirectory() as temp:
                root, sha = Path(temp) / 'incoming', 'a' * 40
                root.mkdir()
                self.make_candidates(root, tag, sha)
                # No releases or tag yet. Stop at draft creation, before any uploads.
                with mock.patch.object(publisher, 'gh_api', side_effect=[[], None, RuntimeError('stop at draft')]) as api:
                    with self.assertRaisesRegex(RuntimeError, 'stop at draft'):
                        publisher.publish('owner/repo', sha, tag, root)
                notes = api.call_args.kwargs['fields']['body']
                self.assertIn(f'Speedball-{tag}-retropie-rpi4-armhf.zip', notes)
                self.assertIn(f'Speedball-{tag}-steamdeck-x86_64.tar.gz', notes)
                pi = next(line for line in notes.splitlines() if 'RetroPie' in line)
                for detail in ('Raspberry Pi 4', '32-bit', 'extract', 'read', 'README.txt', 'hardware validation pending'):
                    self.assertIn(detail.lower(), pi.lower())
                self.assertNotIn('X11', pi)
                self.assertNotIn('Linux uses X11', notes)

    def test_rejects_wrong_sha_altered_or_missing_retropie_zip_and_stage(self):
        tag, sha = 'v1.2.3', 'a' * 40
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            self.make_candidates(root, tag, sha)
            stage = 'retropie-rpi4-armhf'
            pi = root / stage
            archive = pi / 'Speedball-v1.2.3-retropie-rpi4-armhf.zip'
            manifest = pi / 'manifest.json'
            manifest.unlink()
            assets.make_manifest(tag, 'b' * 40, stage, pi)
            with self.assertRaises(ValueError):
                assets.verify(tag, sha, root)
            manifest.unlink()
            assets.make_manifest(tag, sha, stage, pi)
            archive.write_bytes(b'X' * archive.stat().st_size)
            with self.assertRaises(ValueError):
                assets.verify(tag, sha, root)
            archive.unlink()
            with self.assertRaises(ValueError):
                assets.verify(tag, sha, root)
            manifest.unlink()
            pi.rmdir()
            with self.assertRaises(ValueError):
                assets.verify(tag, sha, root)

    def test_verifier_blocks_incomplete_wrong_sha_and_corrupt_artifacts(self):
        tag, sha = 'v1.2.3', 'a' * 40
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            self.make_candidates(root, tag, sha)
            with self.assertRaises(ValueError):
                assets.verify(tag, 'b' * 40, root)
            file = root / 'windows-x64' / 'Speedball-v1.2.3-windows-x64.exe'
            file.write_bytes(b'corrupt')
            with self.assertRaises(ValueError):
                assets.verify(tag, sha, root)
            file.unlink()
            with self.assertRaises(ValueError):
                assets.verify(tag, sha, root)
            file.write_bytes(b'windows-x64.exe')
            (root / 'ubuntu-amd64' / file.name).write_bytes(file.read_bytes())
            with self.assertRaises(ValueError):
                assets.verify(tag, sha, root)


class PublishGuardTest(unittest.TestCase):
    def test_validates_event_and_branch(self):
        publisher.validate_context('workflow_dispatch', 'refs/heads/main', 'main', 'a' * 40, 'v1.2.3')
        for event, ref in [('push', 'refs/heads/main'), ('workflow_dispatch', 'refs/heads/feature')]:
            with self.assertRaises(ValueError):
                publisher.validate_context(event, ref, 'main', 'a' * 40, 'v1.2.3')

    def test_existing_public_or_different_draft_cannot_be_overwritten(self):
        sha = 'a' * 40
        self.assertIsNone(publisher.validate_existing(sha, None, None))
        with self.assertRaises(ValueError):
            publisher.validate_existing(sha, None, sha)
        with self.assertRaises(ValueError):
            publisher.validate_existing(sha, {'draft': False, 'target_commitish': sha}, sha)
        with self.assertRaises(ValueError):
            publisher.validate_existing(sha, {'draft': True, 'target_commitish': 'b' * 40}, None)
        draft = {'id': 42, 'draft': True, 'target_commitish': sha}
        self.assertEqual(publisher.validate_existing(sha, draft, sha), 42)
        with self.assertRaises(ValueError):
            publisher.validate_existing(sha, draft, 'b' * 40)

    def test_unexpected_or_wrong_digest_asset_blocks_draft_resume(self):
        verified = {'candidate.rpm': {'sha256': 'c' * 64, 'size': 5}}
        downloaded = {'name': 'candidate.rpm', 'state': 'uploaded', 'size': 5, 'digest': 'sha256:' + 'c' * 64}
        self.assertEqual(publisher.validate_remote_assets([downloaded], verified), {'candidate.rpm'})
        with self.assertRaises(ValueError):
            publisher.validate_remote_assets([{**downloaded, 'digest': 'sha256:' + 'd' * 64}], verified)
        with self.assertRaises(ValueError):
            publisher.validate_remote_assets([{**downloaded, 'name': 'unknown.rpm'}], verified)


if __name__ == '__main__':
    unittest.main()
