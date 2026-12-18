import io
import os
import stat
import subprocess
import sys
import tarfile
import unittest
import zipfile

import test_retropie_installer as fixtures


class KmsdrmSymbolsTest(unittest.TestCase):
    def test_only_required_sdl_lookups_are_installation_requirements(self):
        header = """#ifndef SDL_KMSDRM_SYM_OPT
#define SDL_KMSDRM_SYM_OPT(rc,fn,params)
#endif
SDL_KMSDRM_SYM(int,drmModeSetCursor2,(int fd, int x))
SDL_KMSDRM_SYM_OPT(int,drmModeAddFB2,(int fd))
SDL_KMSDRM_SYM(void,gbm_surface_release_buffer,(void *surface,
                                              void *buffer))
SDL_KMSDRM_SYM_OPT(int,gbm_bo_get_modifier,(void *bo))
"""
        probe = fixtures.SOURCE / "required-kmsdrm.h"
        self.assertTrue(probe.is_file(), "Missing required-only SDL lookup filter")
        result = subprocess.run(["cc", "-E", "-P", "-x", "c", "-include", probe, "-"],
                                input=header, text=True, capture_output=True, check=True)
        self.assertEqual(result.stdout.split(), ["drmModeSetCursor2", "gbm_surface_release_buffer"])


class ReleasePackageTest(unittest.TestCase):
    def setUp(self):
        self.pi = fixtures.InstallerTest()
        self.addCleanup(self.pi.doCleanups)
        self.pi.setUp()
        self.pi.script.unlink()
        self.pi.payload.unlink()
        self.binary = self.pi.put('build/speedball', fixtures.GAME.decode())
        self.binary.chmod(0o755)
        self.pi.put('build/sprites/player.png', 'pixel')
        self.symbols = self.pi.put('build/kmsdrm-symbols.txt', fixtures.KMSDRM.decode())
        self.zip = self.pi.root / 'release.zip'

    def build(self, ok=True):
        tool = fixtures.SOURCE / 'package.py'
        self.assertTrue(tool.is_file(), 'Missing packaging CLI')
        result = subprocess.run([sys.executable, tool, self.binary.parent, self.zip],
                                capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode == 0, ok, result.stderr)

    def unpack(self):
        self.build()
        with zipfile.ZipFile(self.zip) as release:
            self.assertEqual(sorted(release.namelist()), ['README.txt', 'install.sh', 'speedball.tar.gz'])
            for item in release.infolist():
                self.assertTrue(stat.S_ISREG(item.external_attr >> 16), item.filename)
            installer = release.getinfo('install.sh')
            self.assertEqual(installer.create_system, 3)
            self.assertEqual(stat.S_IMODE(installer.external_attr >> 16), 0o644)
            with tarfile.open(fileobj=io.BytesIO(release.read('speedball.tar.gz'))) as tar:
                self.assertEqual(sorted(tar.getnames()), ['kmsdrm-symbols.txt', 'speedball', 'sprites/player.png'])
                self.assertTrue(all(m.isfile() for m in tar))
                self.assertTrue(tar.getmember('speedball').mode & 0o111)
            release.extractall(self.pi.script.parent)
        for file in self.pi.script.parent.iterdir():
            file.chmod(0o644)

    def test_missing_kmsdrm_symbols_prevent_packaging(self):
        self.symbols.unlink()
        self.build(ok=False)
        self.assertFalse(self.zip.exists())

    def test_repeatable_archive_with_fixed_metadata(self):
        self.build()
        first = self.zip.read_bytes()
        os.utime(self.binary, (1234567890, 1234567890))
        previous = os.umask(0o077)
        try:
            self.build()
        finally:
            os.umask(previous)
        self.assertEqual(first, self.zip.read_bytes())
        with zipfile.ZipFile(self.zip) as release:
            for item in release.infolist():
                self.assertEqual(item.date_time, (1980, 1, 1, 0, 0, 0))
                self.assertEqual(item.external_attr >> 16, stat.S_IFREG | 0o644)
            payload = release.read('speedball.tar.gz')
            self.assertEqual(payload[4:8], bytes(4))  # gzip MTIME
            self.assertFalse(payload[3] & 8)  # no source filename
            with tarfile.open(fileobj=io.BytesIO(payload)) as tar:
                for member in tar:
                    self.assertEqual((member.mtime, member.uid, member.gid), (0, 0, 0))
                    self.assertEqual((member.uname, member.gname), ('', ''))

    def test_extracted_release_lifecycle(self):
        pi = self.pi
        self.unpack()
        pi.invoke(answers='1\ny\n')
        self.assertEqual((pi.game / self.symbols.name).read_bytes(), fixtures.KMSDRM)
        pi.launch('version-one')
        self.binary.write_bytes(fixtures.GAME.replace(b'one', b'two'))
        self.unpack()
        menu = pi.retro / 'retropiemenu'
        menu.mkdir()
        menu_script = menu / 'Install Speedball.sh'
        menu_payload = menu / pi.payload.name
        pi.script.rename(menu_script)
        pi.payload.rename(menu_payload)
        pi.script, pi.payload = menu_script, menu_payload
        payload = pi.payload.read_bytes()
        pi.payload.write_bytes(payload + b'damage')
        before = (pi.game / 'speedball').stat()
        pi.invoke(answers='2\ny\n', ok=False)
        self.assertEqual(before.st_ino, (pi.game / 'speedball').stat().st_ino)
        pi.launch('version-one')
        pi.payload.write_bytes(payload)
        pi.invoke(answers='2\ny\n')
        pi.payload.unlink()
        pi.launch('version-two')
        pi.invoke(answers='3\ny\n')
        self.assertFalse(pi.game.exists())
        self.assertFalse(pi.launcher.exists())

    def test_rejects_nonrelease_inputs(self):
        for name in ['dlc/character-pack-01/music.mp3', '.speedball-install.json', 'audio/music/contributor.mp3']:
            with self.subTest(name=name):
                file = self.pi.put('build/' + name, 'not for release')
                self.build(ok=False)
                self.assertFalse(self.zip.exists())
                file.unlink()
                parent = file.parent
                while parent != self.binary.parent:
                    parent.rmdir()
                    parent = parent.parent
        link = self.binary.parent / 'linked'
        link.symlink_to(self.pi.home)
        self.build(ok=False)
        self.assertFalse(self.zip.exists())
