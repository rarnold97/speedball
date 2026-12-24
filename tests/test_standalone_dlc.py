"""Exercise the actual ZIP and installer entry points in an isolated home."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import zipfile


@unittest.skipUnless(os.getenv('SPEEDBALL_DLC_ZIP'), 'set SPEEDBALL_DLC_ZIP to the built artifact')
class StandaloneDlcTest(unittest.TestCase):
    def test_install_repeat_damage_and_remove(self):
        with tempfile.TemporaryDirectory(prefix='Speedball DLC ') as directory:
            root = Path(directory)
            usb = root / 'USB drive'
            with zipfile.ZipFile(os.environ['SPEEDBALL_DLC_ZIP']) as source:
                tracks = [p for p in source.namelist() if p.startswith('character-pack-01/audio/music/') and p.lower().endswith('.mp3')]
                self.assertEqual(len(tracks), 70)
                source.extractall(usb)
            env = dict(os.environ, APPDATA=str(root / 'App Data'),
                       XDG_DATA_HOME=str(root / 'App Data'), HOME=str(root))
            prefs = root / 'App Data' / 'Speedball' / 'Speedball'
            other = prefs / 'dlc' / 'other-pack'
            other.mkdir(parents=True)
            settings = prefs / 'controller-bindings.json'
            settings.write_text('keep me')
            installed = other.parent / 'character-pack-01'
            if os.name == 'nt':
                launcher = usb / 'install.bat'
            else:
                launcher = usb / 'Install A Nu Perspective.sh'
                (usb / 'install-dlc.sh').rename(launcher)

            def run(action, success=True, reason=None):
                command = (f'cmd.exe /d /s /c ""{launcher}" {action}"' if os.name == 'nt'
                           else ['bash', str(launcher), action])
                result = subprocess.run(command, cwd=root, env=env,
                                        capture_output=True, text=True, timeout=45)
                self.assertEqual(result.returncode == 0, success, result.stdout + result.stderr)

                if reason:
                    self.assertIn(reason, result.stdout + result.stderr)

            payload = usb / 'character-pack-01' / 'manifest.json'
            original = payload.read_bytes()
            payload.write_bytes(original + b'corrupt')
            run('install', False, 'modified')
            self.assertFalse(installed.exists())
            payload.write_bytes(original)
            shutil.copytree(payload.parent, installed)
            run('uninstall', False, 'installer-owned')
            self.assertEqual((installed / 'manifest.json').read_bytes(), original)
            shutil.rmtree(installed)
            run('install')
            self.assertEqual((installed / 'manifest.json').read_bytes(), original)
            run('install', False)
            (installed / 'manual.txt').write_text('do not delete')
            run('uninstall', False)
            self.assertTrue((installed / 'manual.txt').exists())
            (installed / 'manual.txt').unlink()
            run('uninstall')
            self.assertFalse(installed.exists())
            self.assertTrue(other.is_dir())
            self.assertEqual(settings.read_text(), 'keep me')
