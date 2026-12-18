import hashlib
import io
import os
from pathlib import Path
import runpy
import shutil
import signal
import stat
import subprocess
import tarfile
import tempfile
import unittest
from unittest import mock
import xml.etree.ElementTree as ET


SOURCE = Path(__file__).resolve().parents[1] / 'packaging/retropie'
CUSTOM = '<systemList>\n<!-- keep me --><system><name>other</name></system>\n</systemList>\n'
KMSDRM = b'''drmModeGetResources
drmModeSetCrtc
drmModePageFlip
drmModeSetCursor2
drmModeFreeConnector
gbm_create_device
gbm_surface_create
gbm_surface_lock_front_buffer
gbm_surface_release_buffer
gbm_device_destroy
'''
GAME = b'''#!/bin/sh
case "$1" in
  --check-assets) test -s "$(dirname "$0")/sprites/player.png" ;;
  --retropie) echo version-one >&2; exit 23 ;;
  *) exit 91 ;;
esac
'''


class InstallerTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix='Speedball test ')
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.home = self.root / 'home'
        self.retro = self.home / 'RetroPie'
        self.retro.mkdir(parents=True)
        self.game = self.retro / 'ports/speedball'
        self.ports = self.retro / 'roms/ports'
        self.launcher = self.ports / 'Speedball.sh'
        self.config = self.put('etc/emulationstation/es_systems.cfg', CUSTOM)
        self.config.chmod(0o640)
        self.local = self.home / '.emulationstation/es_systems.cfg'
        self.put('proc/device-tree/model', 'Raspberry Pi 4 Model B Rev 1.2\0')
        self.put('etc/os-release', 'ID=raspbian\nVERSION_ID="10"\nVERSION_CODENAME=buster\n')
        self.put('usr/bin/dpkg', '#!/bin/sh\necho armhf\n').chmod(0o755)
        self.put('usr/bin/ldd', '#!/bin/sh\necho "libc.so.6 => /lib/libc.so.6"\n').chmod(0o755)
        self.script = self.root / 'USB drive/install.sh'
        self.script.parent.mkdir()
        self.payload = self.script.with_name('speedball.tar.gz')
        self.package()

    def put(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        return path

    def package(self, game=GAME, extra=(), kmsdrm=KMSDRM):
        with tarfile.open(self.payload, 'w:gz') as archive:
            for name, content in [('speedball', game), ('sprites/player.png', b'pixel'),
                                  ('kmsdrm-symbols.txt', kmsdrm), *extra]:
                if isinstance(content, tarfile.TarInfo):
                    archive.addfile(content)
                else:
                    member = tarfile.TarInfo(name)
                    member.mode = 0o755 if name == 'speedball' else 0o644
                    member.size = len(content)
                    archive.addfile(member, io.BytesIO(content))
        for name in ('install.sh.in', 'installer.py', 'Speedball.sh'):
            self.assertTrue((SOURCE / name).is_file(), 'Missing ' + name)
        template = (SOURCE / 'install.sh.in').read_text()
        self.script.write_text(template.replace('@INSTALLER_PY@', (SOURCE / 'installer.py').read_text())
                              .replace('@LAUNCHER@', (SOURCE / 'Speedball.sh').read_text())
                              .replace('@PAYLOAD_SHA256@', hashlib.sha256(self.payload.read_bytes()).hexdigest()))
        self.script.chmod(0o644)

    def invoke(self, *args, answers='y\n', ok=True):
        result = subprocess.run(['bash', self.script, '--sandbox', self.root, *args], cwd=self.home,
                                input=answers, text=True, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=10, env=dict(os.environ, HOME=str(self.home)))
        self.assertEqual(result.returncode == 0, ok, result.stdout)
        self.assertNotIn('Traceback', result.stdout)
        return result.stdout

    def entries(self, path):
        return ET.parse(path).findall("./system[name='ports']")

    def launch(self, expected):
        result = subprocess.run(['bash', self.launcher], cwd=self.root, timeout=5,
                                env=dict(os.environ, HOME=str(self.home), SDL_VIDEODRIVER='offscreen'))
        self.assertEqual(result.returncode, 23)
        self.assertIn(expected, (self.home / 'speedball.log').read_text().splitlines()[-1])

    def test_only_launcher_forces_kmsdrm(self):
        self.package(b'''#!/bin/sh
case "$1" in
  --check-assets) test "$SDL_VIDEODRIVER" = dummy ;;
  --retropie) echo "$SDL_VIDEODRIVER"; exit 23 ;;
  *) exit 91 ;;
esac
''')
        with mock.patch.dict(os.environ, SDL_VIDEODRIVER='dummy'):
            self.invoke('install')
        self.launch('kmsdrm')

    def backups(self, path):
        return sorted(path.parent.glob('es_systems.cfg.speedball-*.bak'))

    def test_override_and_standard_symlinks_survive_upgrade_and_removal(self):
        shared = self.put('opt/retropie/configs/all/emulationstation/es_systems.cfg', CUSTOM)
        self.local.parent.symlink_to(shared.parent)
        self.invoke('install')
        self.assertEqual(self.config.read_text(), CUSTOM)
        self.assertEqual(len(self.entries(shared)), 1)
        self.package(GAME.replace(b'one', b'two'))
        self.invoke('update')
        self.launch('version-two')
        self.assertEqual(len(self.backups(shared)), 1)
        backup = self.backups(shared)[0]
        self.assertEqual(backup.read_text(), CUSTOM)
        shared.write_text(shared.read_text().replace('other', 'third-party'))
        self.payload.unlink()
        self.invoke('uninstall')
        self.assertEqual(self.entries(shared), [])
        self.assertIn('third-party', shared.read_text())
        self.assertTrue(self.local.parent.is_symlink())
        self.assertEqual(backup.read_text(), CUSTOM)
        self.assertEqual(len(self.backups(shared)), 2)
        self.assertFalse(self.launcher.exists())
        self.assertFalse(self.game.exists())

    def test_reuses_compatible_global_link_without_claiming_it(self):
        entry = ('<system><name>ports</name><path>' + str(self.ports) + '</path>'
                 '<extension>.sh .SH .py</extension><command>bash %ROM%</command></system>')
        text = CUSTOM.replace('</systemList>', entry + '</systemList>')
        shared = self.put('opt/retropie/configs/all/emulationstation/es_systems.cfg', text)
        self.config.unlink()
        self.config.symlink_to(shared)
        self.invoke('install')
        self.invoke('uninstall')
        self.assertTrue(self.config.is_symlink())
        self.assertEqual(shared.read_text(), text)
        self.assertFalse(self.backups(shared))

    def test_uninstall_preserves_settings_and_another_port(self):
        settings = self.put('home/.local/share/Speedball/settings', 'mine')
        self.invoke('install')
        other = self.put('home/RetroPie/roms/ports/Another.sh', 'also mine')
        self.payload.unlink()
        self.invoke(answers='3\ny\n\n')
        self.assertEqual(settings.read_text(), 'mine')
        self.assertEqual(other.read_text(), 'also mine')
        self.assertEqual(len(self.entries(self.config)), 1)
        self.assertFalse(self.launcher.exists())
        self.assertFalse(self.game.exists())

    def test_uninstall_leaves_edited_entry_and_unowned_files(self):
        self.invoke('install')
        changed = self.config.read_text().replace('bash %ROM%', 'custom %ROM%')
        self.config.write_text(changed)
        extra = self.put('home/RetroPie/ports/speedball/sprites/extra', 'extra')
        edited = self.game / 'sprites/player.png'
        edited.write_bytes(b'my artwork')
        self.launcher.write_text('mine now')
        self.invoke('uninstall')
        self.assertEqual(self.config.read_text(), changed)
        self.assertEqual(extra.read_text(), 'extra')
        self.assertEqual(edited.read_bytes(), b'my artwork')
        self.assertEqual(self.launcher.read_text(), 'mine now')
        self.assertFalse((self.game / 'speedball').exists())

    def test_malformed_or_conflicting_override_never_falls_back(self):
        entry = ('<system><name>ports</name><path>~/RetroPie/roms/ports</path>'
                 '<extension>.sh .SH</extension><command>bash %ROM%</command></system>')
        self.local.parent.mkdir()
        for content in ['<broken', '<other/>', entry * 2, entry.replace('~/RetroPie', '/elsewhere'),
                        entry.replace('bash', 'other'), entry.replace('.sh', '.py')]:
            with self.subTest(content=content):
                text = '<systemList>' + content + '</systemList>' if content.startswith('<system>') else content
                self.local.write_text(text)
                self.invoke('install', ok=False)
                self.assertEqual(self.local.read_text(), text)
                self.assertEqual(self.config.read_text(), CUSTOM)
                self.assertFalse(self.launcher.exists())
                self.assertFalse(self.game.exists())

    def test_refuses_unknown_paths_and_links(self):
        self.ports.mkdir(parents=True)
        self.launcher.write_text('unrelated')
        self.invoke('install', ok=False)
        self.assertEqual(self.launcher.read_text(), 'unrelated')
        self.launcher.unlink()
        self.game.mkdir(parents=True)
        self.invoke('install', ok=False)
        self.game.rmdir()
        self.game.symlink_to(self.home)
        self.invoke('install', ok=False)
        self.assertTrue(self.game.is_symlink())
        self.game.unlink()
        self.local.parent.mkdir()
        unknown = self.put('elsewhere', CUSTOM)
        self.local.symlink_to(unknown)
        self.invoke('install', ok=False)
        self.assertEqual(unknown.read_text(), CUSTOM)
        self.assertEqual(self.config.read_text(), CUSTOM)

    def test_no_permission_to_change_config(self):
        self.config.chmod(0o444)
        self.config.parent.chmod(0o555)
        try:
            self.assertIn('es_systems.cfg', self.invoke('install', ok=False))
            self.assertFalse(self.game.exists())
            self.assertFalse(self.launcher.exists())
            self.assertEqual(self.config.read_text(), CUSTOM)
        finally:
            self.config.parent.chmod(0o755)

    def test_inaccessible_override_does_not_edit_global_config(self):
        self.local.parent.mkdir()
        self.local.write_text(CUSTOM)
        self.local.parent.chmod(0)
        try:
            self.invoke('install', ok=False)
            self.assertEqual(self.config.read_text(), CUSTOM)
        finally:
            self.local.parent.chmod(0o755)

    def test_preserves_other_xml_bytes_and_removes_only_the_original_entry(self):
        text = "<?xml version='1.0'?>\n" + CUSTOM.replace('<system>', "<system custom='true'>")
        self.config.write_text(text)
        self.invoke('install')
        self.assertIn("<system custom='true'>", self.config.read_text())
        self.invoke('uninstall')
        self.assertEqual(self.config.read_text(), text)

    def test_protected_config_commit_uses_only_noninteractive_file_tools(self):
        # Only emulate the privileged OS boundary. Never run sudo, even if the implementation changes.
        def local_tools(command, **kwargs):
            self.assertEqual(command[:2], ['/usr/bin/sudo', '-n'])
            tool = command[2]
            dest = Path(command[-1])
            self.assertEqual(dest.parent, self.config.parent)
            output = b''
            if tool == '/bin/mktemp':
                with tempfile.NamedTemporaryFile(dir=str(dest.parent), prefix='es_systems.cfg.speedball-',
                                                 suffix=dest.suffix, delete=False) as tmp:
                    output = os.fsencode(tmp.name + '\n')
            elif tool == '/bin/cp':
                self.assertEqual(Path(command[-2]), self.config)
                shutil.copy2(self.config, dest)
            elif tool == '/usr/bin/tee':
                dest.write_bytes(kwargs['input'])
            elif tool == '/bin/mv':
                self.assertEqual(dest, self.config)
                Path(command[-2]).replace(dest)
            elif tool == '/bin/rm':
                dest.unlink()
            else:
                self.fail('Unexpected privileged command: ' + tool)
            return subprocess.CompletedProcess(command, 0, output)

        code = runpy.run_path(str(SOURCE / 'installer.py'))

        updated = CUSTOM.replace('other', 'custom').encode()
        with mock.patch('subprocess.run', side_effect=local_tools), mock.patch('sys.stdout', new_callable=io.StringIO):
            code['protected_config'](self.config, CUSTOM.encode(), updated, lambda: True)
        self.assertEqual(self.config.read_bytes(), updated)
        self.assertEqual(self.backups(self.config)[0].read_text(), CUSTOM)
        self.assertEqual(stat.S_IMODE(self.config.stat().st_mode), 0o640)

    def test_denied_privileged_selection_rolls_back_without_running_sudo(self):
        self.invoke('install')
        code = runpy.run_path(str(SOURCE / 'installer.py'))
        path = mock.MagicMock(spec=Path)
        path.__str__.return_value = '/etc/emulationstation/es_systems.cfg'
        path.parents = [path.parent]
        for part in (path, path.parent):
            part.lstat.return_value = mock.Mock(st_uid=0, st_mode=0o755)
            part.is_symlink.return_value = False
        denied = subprocess.CalledProcessError(1, 'sudo -n')
        with mock.patch('os.access', return_value=False), mock.patch('subprocess.run', side_effect=denied) as run:
            with self.assertRaisesRegex(ValueError, 'Permission denied'):
                with code['transaction'](self.game.parent) as (work, move):
                    move(self.game, work / 'old-game')
                    move(self.launcher, work / 'old-launcher')
                    code['write_config'](path, CUSTOM.encode(), b'<systemList/>', None, lambda: True)
            self.assertEqual(run.call_args[0][0][:3], ['/usr/bin/sudo', '-n', '/bin/mktemp'])
            run.reset_mock()
            path.parent.lstat.return_value.st_mode = 0o777
            with self.assertRaisesRegex(ValueError, 'Permission denied'):
                code['write_config'](path, CUSTOM.encode(), b'<systemList/>', None, lambda: True)
            run.assert_not_called()
        self.launch('version-one')

    def terminal(self, keys, ok=True, **env):
        master, slave = os.openpty()
        try:
            os.write(master, keys.encode())
            result = subprocess.run([shutil.which('bash'), self.script, '--sandbox', self.root], cwd=self.home,
                                    stdin=slave, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    timeout=10, env=dict(os.environ, HOME=str(self.home), **env))
        finally:
            os.close(slave)
            os.close(master)
        self.assertEqual(result.returncode == 0, ok, result.stdout)
        return result.stdout

    def test_missing_python_explains_and_pauses_only_on_terminal(self):
        path = str(self.script.parent)
        output = self.terminal('\n', ok=False, PATH=path)
        self.assertIn('Python 3', output)
        self.assertIn('Press Enter', output)
        result = subprocess.run([shutil.which('bash'), self.script], env={'PATH': path}, input='',
                                text=True, capture_output=True, timeout=5)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('Python 3', result.stderr)
        self.assertNotIn('Press Enter', result.stderr + result.stdout)

    def test_dialog_cancel_and_escape_do_not_fall_through_to_text(self):
        self.script = self.script.with_name('Install Speedball.sh')
        self.package()
        tool = self.put('tools/dialog', '#!/bin/sh\nexit "$STATUS"\n')
        tool.chmod(0o755)
        for status in ('1', '255'):
            output = self.terminal('1\ny\n\n', STATUS=status, PATH=str(tool.parent) + os.pathsep + os.environ['PATH'])
            self.assertNotIn('1 Install', output)
            self.assertFalse(self.game.exists())

    def test_dialog_failure_uses_text_and_preserves_result(self):
        self.script = self.script.with_name('Install Speedball.sh')
        self.package()
        tool = self.put('tools/dialog', '''#!/bin/sh
case " $* " in
    *" $FAIL "*) exit "${DIALOG_ERROR:-255}" ;;
    *" --menu "*) echo install ;;
esac
''')
        tool.chmod(0o755)
        path = str(tool.parent) + os.pathsep + os.environ['PATH']
        output = self.terminal('1\nn\n', FAIL='--menu', PATH=path)
        self.assertIn('1 Install', output)
        self.assertFalse(self.game.exists())
        output = self.terminal('y\n\n', FAIL='--yesno', PATH=path)
        self.assertIn('[y/N]', output)
        self.assertIn('Restart EmulationStation', output)
        self.assertIn('Press Enter', output)
        self.launch('version-one')
        output = self.terminal('\n', FAIL='--msgbox', PATH=path)
        self.assertIn('Restart EmulationStation', output)
        self.assertIn('Press Enter', output)
        self.payload.unlink()
        output = self.terminal('\n', ok=False, FAIL='--msgbox', PATH=path)
        self.assertIn('speedball.tar.gz', output)
        self.assertIn('Press Enter', output)

    def test_interactive_retropie_dialog_and_terminal_fallback(self):
        dialog = self.put('tools/dialog', '''#!/bin/sh
echo "$*" >> "$HOME/dialog.log"
case " $* " in
    *" --menu "*) echo "$CHOICE" ;;
    *" --yesno "*) test "$CONFIRM" = yes ;;
    *" --msgbox "*)
        if test "$CHOICE" = install; then kill -INT "$PPID"; fi
        exit 0 ;;
    *) exit 2 ;;
esac
''')
        dialog.chmod(0o755)
        log = self.home / 'dialog.log'

        def interactive(action, confirm='yes', keys='\n\n', ok=True):
            log.write_text('')
            self.terminal(keys, ok, CHOICE=action, CONFIRM=confirm,
                          PATH=str(dialog.parent) + os.pathsep + os.environ['PATH'])
            return log.read_text()

        self.assertEqual(interactive('install', keys='1\nn\n\n'), '')  # ordinary terminal
        menu = self.script.with_name('Install Speedball.sh')
        self.script.rename(menu)
        self.script = menu
        prompts = interactive('install', confirm='no')
        self.assertIn('--menu', prompts)
        self.assertIn('--defaultno', prompts)
        self.assertIn('--yesno', prompts)
        self.assertFalse(self.game.exists())
        result = interactive('install')
        self.assertIn('--msgbox', result)
        self.assertIn('Restart EmulationStation', result)
        self.launch('version-one')
        self.payload.write_bytes(b'bad')
        failure = interactive('update', ok=False)
        self.assertIn('--msgbox', failure)
        self.assertIn('SHA-256', failure)
        self.payload.unlink()
        self.assertIn('Restart EmulationStation', interactive('uninstall'))
        self.assertFalse(self.game.exists())

    def test_confirmation_defaults_to_no(self):
        self.invoke(answers='1\n\n')
        self.invoke('install', answers='n\n')
        self.assertFalse(self.game.exists())
        self.assertFalse(self.launcher.exists())
        self.assertEqual(self.config.read_text(), CUSTOM)

    def test_unsupported_platform(self):
        for name, text in [('proc/device-tree/model', 'Raspberry Pi 3 Model B'),
                           ('etc/os-release', 'ID=debian\nVERSION_ID="10"'),
                           ('etc/os-release', 'ID=raspbian\nVERSION_ID="11"'),
                           ('usr/bin/dpkg', '#!/bin/sh\necho arm64\n')]:
            with self.subTest(name=name, text=text):
                path = self.root / name
                old = path.read_text()
                path.write_text(text)
                self.invoke('install', ok=False)
                self.assertFalse(self.game.exists())
                self.assertEqual(self.config.read_text(), CUSTOM)
                path.write_text(old)

    def test_rejects_traversal_links_and_special_members(self):
        outside = self.root / 'outside'
        for kind in (tarfile.SYMTYPE, tarfile.LNKTYPE, tarfile.FIFOTYPE, tarfile.CHRTYPE):
            member = tarfile.TarInfo('bad')
            member.type = kind
            member.linkname = 'speedball'
            self.package(extra=[('bad', member)])
            self.invoke('install', ok=False)
        for name in (str(outside), '../outside', 'sprites/../../outside', 'speedball', '.speedball-install.json'):
            with self.subTest(name=name):
                self.package(extra=[(name, b'x')])
                self.invoke('install', ok=False)
                self.assertFalse(outside.exists())
                self.assertFalse(self.game.exists())
                self.assertEqual(self.config.read_text(), CUSTOM)

    def runtime_cache(self):
        names = ['libdrm.so.2', 'libgbm.so.1', 'libEGL.so.1', 'libGLESv2.so.2', 'libasound.so.2', 'libudev.so.1']
        cache = '#!/bin/sh\n[ "$1" = -p ] || exit 1\n' + ''.join(
            'echo "  {0} (libc6) => /lib/{0}"\n'.format(name) for name in names)
        probe = self.put('sbin/ldconfig', cache)
        probe.chmod(0o755)
        return probe, names

    def test_missing_sdl_dlopen_libraries_prevent_activation(self):
        self.invoke('install')
        self.package(GAME.replace(b'one', b'two'))
        probe, names = self.runtime_cache()
        cache = probe.read_text()
        for name in names:
            with self.subTest(missing=name):
                probe.write_text(cache.replace(name, name + '0'))
                self.assertIn(name, self.invoke('update', ok=False))
                self.launch('version-one')
        probe.write_text(cache)
        with mock.patch('ctypes.CDLL'):
            self.embedded(ok=True)
        self.launch('version-two')

    def test_cached_but_unloadable_library_blocks_activation(self):
        self.invoke('install')
        self.package(GAME.replace(b'one', b'two'))
        self.runtime_cache()
        with mock.patch('ctypes.CDLL', side_effect=OSError('wrong ELF class')):
            output = self.embedded()
        self.assertIn('wrong ELF class', output)
        self.assertIn('libdrm.so.2', output)
        self.launch('version-one')

    def test_incomplete_kmsdrm_list_cannot_bypass_checks(self):
        self.invoke('install')
        self.runtime_cache()
        for symbol in (b'drmModeSetCursor2', b'gbm_surface_release_buffer'):
            with self.subTest(missing=symbol):
                self.package(GAME.replace(b'one', b'two'), kmsdrm=KMSDRM.replace(symbol + b'\n', b''))
                with mock.patch('ctypes.CDLL'):
                    self.assertIn(symbol.decode(), self.embedded())
                self.launch('version-one')

    def test_runtime_library_without_required_symbol_blocks_activation(self):
        self.invoke('install')
        self.package(GAME.replace(b'one', b'two'))
        self.runtime_cache()
        for library, symbol in [('libdrm.so.2', 'drmModePageFlip'), ('libgbm.so.1', 'gbm_surface_lock_front_buffer'),
                                ('libdrm.so.2', 'drmModeSetCursor2'), ('libgbm.so.1', 'gbm_surface_release_buffer'),
                                ('libdrm.so.2', 'drmModeFreeConnector'), ('libgbm.so.1', 'gbm_device_destroy'),
                                ('libEGL.so.1', 'eglSwapBuffers'), ('libGLESv2.so.2', 'glDrawArrays'),
                                ('libasound.so.2', 'snd_pcm_writei'), ('libudev.so.1', 'udev_monitor_new_from_netlink')]:
            with self.subTest(missing=symbol):
                def load(name, mode):
                    handle = mock.Mock()
                    if name == library:
                        delattr(handle, symbol)
                    return handle

                with mock.patch('ctypes.CDLL', side_effect=load):
                    output = self.embedded()
                self.assertIn(library, output)
                self.assertIn(symbol, output)
                self.launch('version-one')

    def test_corruption_bad_assets_and_missing_libraries_leave_old_game_playable(self):
        self.invoke('install')
        self.payload.write_bytes(self.payload.read_bytes()[:50])
        self.assertIn('SHA-256', self.invoke('update', ok=False))
        self.package(b'#!/bin/sh\nexit 45\n')
        self.assertIn('check-assets', self.invoke('update', ok=False))
        self.package(GAME.replace(b'one', b'two'))
        self.put('usr/bin/ldd', '#!/bin/sh\necho "libbad.so => not found"\n')
        self.assertIn('libbad.so', self.invoke('update', ok=False))
        self.launch('version-one')
        self.assertEqual(len(self.backups(self.config)), 1)
        self.assertEqual(self.backups(self.config)[0].read_text(), CUSTOM)

    def embedded(self, action='update', ok=False):
        # Exercise the same entry point in-process for OS conditions that a fixture cannot create.
        code = runpy.run_path(str(SOURCE / 'installer.py'))
        with mock.patch('sys.argv', ['installer', str(self.script), '--sandbox', str(self.root), action]), \
                mock.patch('builtins.input', return_value='y'), mock.patch('sys.stdout', new_callable=io.StringIO) as out, \
                mock.patch('sys.stderr', new_callable=io.StringIO) as err:
            try:
                code['main'](hashlib.sha256(self.payload.read_bytes()).hexdigest(), (SOURCE / 'Speedball.sh').read_text())
            except SystemExit as stopped:
                self.assertEqual(stopped.code, 1)
                self.assertFalse(ok, err.getvalue())
            else:
                self.assertTrue(ok, out.getvalue())
            return out.getvalue() + err.getvalue()

    def test_no_space_for_staging(self):
        self.invoke('install')
        self.package(GAME.replace(b'one', b'two'))
        usage = shutil.disk_usage(self.root)._replace(free=1)
        with mock.patch('shutil.disk_usage', return_value=usage):
            self.assertIn('space', self.embedded())
        self.launch('version-one')

    def test_update_keeps_files_added_during_staging(self):
        self.invoke('install')
        self.package(b'#!/bin/sh\necho custom > "$HOME/RetroPie/ports/speedball/extra"\n')
        self.invoke('update', ok=False)
        self.assertEqual((self.game / 'extra').read_text(), 'custom\n')
        self.launch('version-one')

    def test_update_aborts_if_active_configuration_changes_during_staging(self):
        self.invoke('install')
        self.package(b'''#!/bin/sh
mkdir "$HOME/.emulationstation"
echo '<systemList/>' > "$HOME/.emulationstation/es_systems.cfg"
''')
        self.invoke('update', ok=False)
        self.assertEqual(self.local.read_text(), '<systemList/>\n')
        self.launch('version-one')

    def test_uninstall_rechecks_ports_after_preparing_the_xml(self):
        self.invoke('install')
        original = self.config.read_bytes()
        other = self.ports / 'Late.sh'
        fsync = os.fsync

        def add_port(fd):
            fsync(fd)
            if len(self.backups(self.config)) == 2:
                other.write_text('my port')

        with mock.patch('os.fsync', side_effect=add_port):
            self.embedded('uninstall', ok=True)
        self.assertEqual(other.read_text(), 'my port')
        self.assertEqual(self.config.read_bytes(), original)
        self.assertFalse(self.launcher.exists())
        self.assertFalse(self.game.exists())

    def test_captured_changes_are_rolled_back_instead_of_discarded(self):
        self.invoke('install')
        self.package(GAME.replace(b'one', b'two'))
        original = self.config.read_bytes()
        rename = os.rename
        for action in ('update', 'uninstall'):
            for path in (self.game / 'sprites/player.png', self.game / '.speedball-install.json', self.launcher):
                with self.subTest(action=action, path=path.name):
                    content = path.read_bytes()
                    published = []

                    def edit_after_capture(source, target):
                        rename(source, target)
                        if Path(target) in (self.game, self.launcher) and not Path(source).name.startswith('old-'):
                            published.append(target)
                        if Path(source) == self.launcher and Path(target).name == 'old-launcher':
                            captured = Path(target) if path == self.launcher else (
                                Path(target).parent / 'old-game' / path.relative_to(self.game))
                            captured.write_bytes(content + b'changed')

                    with mock.patch('os.rename', side_effect=edit_after_capture):
                        self.embedded(action)
                    self.assertEqual(path.read_bytes(), content + b'changed')
                    self.assertEqual(self.config.read_bytes(), original)
                    path.write_bytes(content)
                    self.assertEqual(published, [], 'Replacement was visible before validation failed')
                    self.launch('version-one')

    def test_rollback_recovers_changes_made_to_published_files(self):
        self.invoke('install')
        self.package(GAME.replace(b'one', b'two'))
        self.config.write_text(CUSTOM)
        for path in (self.game / 'sprites/extra.png', self.game / 'sprites/player.png',
                     self.game / '.speedball-install.json', self.launcher):
            with self.subTest(path=path.name):
                previous = set(self.game.parent.iterdir())

                def fail_xml(source, target):
                    self.assertEqual(Path(target), self.config)
                    self.assertIn(b'version-two', (self.game / 'speedball').read_bytes())
                    path.write_bytes(b'player edit')
                    raise PermissionError('XML commit failed')

                with mock.patch('os.replace', side_effect=fail_xml):
                    output = self.embedded()
                self.assertIn('XML commit failed', output)
                self.assertEqual(self.config.read_text(), CUSTOM)
                self.launch('version-one')
                retained = set(self.game.parent.iterdir()) - previous
                self.assertEqual(len(retained), 1)
                recovery = retained.pop()
                self.assertEqual(stat.S_IMODE(recovery.stat().st_mode), 0o700)
                self.assertIn(str(recovery), output)
                copies = [p for p in recovery.rglob(path.name) if p.read_bytes() == b'player edit']
                self.assertEqual(len(copies), 1)

    def test_config_edit_at_publication_triggers_recovery(self):
        self.invoke('install')
        self.package(GAME.replace(b'one', b'two'))
        self.config.write_text(CUSTOM)
        changed = CUSTOM.replace('other', 'another system')
        rename = os.rename

        def publish(source, target):
            rename(source, target)
            if Path(target) == self.game and Path(source).name == 'new':
                self.config.write_text(changed)
                (self.game / 'my-file').write_text('mine')

        with mock.patch('os.rename', side_effect=publish):
            self.assertIn('Configuration changed', self.embedded())
        self.assertEqual(self.config.read_text(), changed)
        self.launch('version-one')
        self.assertEqual([p.read_text() for p in self.game.parent.rglob('my-file')], ['mine'])
        self.assertFalse((self.game / 'my-file').exists())

    def test_signal_after_xml_replace_does_not_report_a_failed_update(self):
        self.invoke('install')
        self.package(GAME.replace(b'one', b'two'))
        self.config.write_text(CUSTOM)
        replace = os.replace

        def committed(source, target):
            replace(source, target)
            if Path(target) == self.config:
                os.kill(os.getpid(), signal.SIGINT)

        with mock.patch('os.replace', side_effect=committed):
            self.assertIn('complete', self.embedded(ok=True))
        self.assertEqual(len(self.entries(self.config)), 1)
        self.launch('version-two')

    def test_interruption_immediately_after_rename_preserves_old_files(self):
        self.invoke('install')
        self.package(GAME.replace(b'one', b'two'))
        rename = os.rename

        def interrupt(source, target, *args, **kwargs):
            rename(source, target, *args, **kwargs)
            if Path(source) == self.game:
                raise KeyboardInterrupt

        with mock.patch('os.rename', side_effect=interrupt):
            self.embedded()
        self.assertTrue((self.game / 'speedball').is_file())
        self.launch('version-one')

    def test_interruption_at_xml_commit_rolls_back_game_and_launcher(self):
        self.invoke('install')
        self.config.write_text(CUSTOM)
        self.package(GAME.replace(b'one', b'two'))
        with mock.patch('os.replace', side_effect=KeyboardInterrupt):
            self.embedded()
        self.launch('version-one')
        self.assertEqual(self.config.read_text(), CUSTOM)
        self.assertEqual([p.read_text() for p in self.backups(self.config)], [CUSTOM, CUSTOM])
        self.assertEqual(list(self.game.parent.iterdir()), [self.game])
        self.invoke('update')
        self.launch('version-two')

    def test_terminated_staging_does_not_leave_an_incomplete_install(self):
        self.invoke('install')
        self.package(b'#!/bin/sh\nkill -TERM "$PPID"\n')
        self.invoke('update', ok=False)
        self.launch('version-one')
        self.assertEqual(list(self.game.parent.iterdir()), [self.game])

    def test_install_twice_then_launch_without_usb(self):
        self.assertIn('EmulationStation', self.invoke('install'))
        renamed = self.script.with_name('Install Speedball.sh')
        self.script.rename(renamed)
        self.script = renamed
        self.invoke(answers='1\ny\n\n')
        ports_entries = self.entries(self.config)
        self.assertEqual(len(ports_entries), 1)
        entry = ports_entries[0]
        self.assertEqual(entry.findtext('path'), '~/RetroPie/roms/ports')
        self.assertEqual(entry.findtext('extension'), '.sh .SH')
        self.assertEqual(entry.findtext('command'), 'bash %ROM%')
        self.assertIn('<!-- keep me -->', self.config.read_text())
        self.assertEqual(ET.parse(self.config).findtext('./system/name'), 'other')
        self.assertEqual(stat.S_IMODE(self.config.stat().st_mode), 0o640)
        self.assertFalse(self.local.exists())
        self.payload.unlink()
        self.script.unlink()
        self.launch('version-one')
