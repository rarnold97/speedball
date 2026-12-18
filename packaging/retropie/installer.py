"""Offline, per-player Speedball installer. Embedded by install.sh.in."""
import argparse
from contextlib import ExitStack, contextmanager, suppress
import ctypes
import fcntl
import hashlib
import json
import os
from pathlib import Path
import shutil
import signal
import stat
import subprocess
import sys
import tarfile
import tempfile
from xml.dom import minidom
from xml.parsers.expat import ExpatError


MANIFEST = '.speedball-install.json'
PORTS = '''<system>
    <name>ports</name>
    <fullname>Ports</fullname>
    <path>~/RetroPie/roms/ports</path>
    <extension>.sh .SH</extension>
    <command>bash %ROM%</command>
    <platform>ports</platform>
    <theme>ports</theme>
  </system>'''


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest(path):
    result = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            result.update(chunk)
    return result.hexdigest()


def active_config(root, home):
    local = home / '.emulationstation/es_systems.cfg'
    global_cfg = root / 'etc/emulationstation/es_systems.cfg'
    shared = root / 'opt/retropie/configs/all/emulationstation/es_systems.cfg'
    try:
        local.lstat()
        path = local
    except FileNotFoundError:
        path = global_cfg
    target = path.resolve(strict=True)
    require(target in (local, global_cfg, shared) and target.is_file(),
            'Unexpected es_systems.cfg link: {}. Check your RetroPie layout.'.format(path))
    return target


def systems(data):
    require(b'<!DOCTYPE' not in data, 'Unsupported XML doctype')
    doc = minidom.parseString(data.decode('utf-8'))
    require(doc.documentElement.tagName == 'systemList', 'Expected <systemList>')
    return doc


def field(node, name):
    fields = [x for x in node.childNodes if x.nodeName == name]
    require(len(fields) == 1, 'Missing or duplicate <{}>'.format(name))
    return ''.join(x.data for x in fields[0].childNodes if x.nodeType == x.TEXT_NODE).strip()


def ports_entries(doc):
    return [x for x in doc.documentElement.childNodes if x.nodeName == 'system'
            and field(x, 'name').lower() == 'ports']


def edit_ports(data, directory, owned, removing):
    doc = systems(data)
    entries = ports_entries(doc)
    inserted = ('  ' + PORTS + '\n').encode()
    unchanged = len(entries) == 1 and entries[0].toxml() == PORTS and data.count(inserted) == 1
    if removing:
        if not (owned and unchanged):
            return data, False
        updated = data.replace(inserted, b'', 1)
    elif entries:
        entry = entries[0]
        require(len(entries) == 1 and field(entry, 'name') == 'ports'
                and field(entry, 'path').rstrip('/') in ('~/RetroPie/roms/ports', str(directory))
                and '.sh' in field(entry, 'extension').split()
                and field(entry, 'command') == 'bash %ROM%',
                'Conflicting Ports system. Check path, .sh extension and bash %ROM%.')
        return data, owned and unchanged
    else:
        # Preserve comments, quoting and whitespace outside the new element. Reparse
        # the result so a closing tag in a comment can never count as a successful edit.
        before, end, after = data.rpartition(b'</systemList>')
        if not end:  # Empty, self-closing system list.
            require(not doc.documentElement.childNodes, 'Unexpected systemList closing tag')
            doc.documentElement.appendChild(doc.createTextNode('\n'))
            before, end, after = doc.toxml(encoding='utf-8').rpartition(b'</systemList>')
        updated = before + inserted + end + after
    result = ports_entries(systems(updated))
    require(not result if removing else len(result) == 1 and result[0].toxml() == PORTS,
            'Unable to safely edit Ports')
    return updated, not removing


def protected_config(path, original, updated, before_replace):
    # Only system file utilities cross the privilege boundary. Never run a shell,
    # Python, the installer or any code from the USB drive under sudo.
    def sudo(*command, data=None):
        return subprocess.run(['/usr/bin/sudo', '-n', *command], input=data, check=True,
                              stdout=subprocess.PIPE, cwd='/').stdout

    def copy(suffix):
        template = str(path) + '.speedball-XXXXXXXX' + suffix
        target = Path(os.fsdecode(sudo('/bin/mktemp', template).strip()))
        require(target.parent == path.parent and target.name.startswith(path.name + '.speedball-'),
                'Invalid temporary configuration path')
        sudo('/bin/cp', '-p', '--', path, target)
        return target

    backup = copy('.bak')
    print('Backup:', backup)
    require(backup.read_bytes() == original, 'Configuration changed. Retry.')
    temp = copy('.tmp')
    try:
        sudo('/usr/bin/tee', '--', temp, data=updated)
        require(temp.read_bytes() == updated and path.read_bytes() == original,
                'Configuration changed. Retry.')
        if before_replace():
            sudo('/bin/mv', '-fT', '--', temp, path)
    finally:
        if temp.exists():
            sudo('/bin/rm', '--', temp)


def write_config(path, original, updated, sandbox, before_replace):
    if original == updated:
        before_replace()
        return
    info = path.stat()
    if not (os.access(path.parent, os.W_OK) and os.access(path, os.W_OK)):
        message = 'Permission denied. Ask an administrator to check {}'.format(path)
        require(not sandbox and str(path) in ('/etc/emulationstation/es_systems.cfg',
                '/opt/retropie/configs/all/emulationstation/es_systems.cfg'), message)
        for part in (path, *path.parents):
            attrs = part.lstat()
            require(attrs.st_uid == 0 and not attrs.st_mode & 0o022 and not part.is_symlink(), message)
        try:
            return protected_config(path, original, updated, before_replace)
        except (OSError, subprocess.SubprocessError) as error:
            raise ValueError('{}: {}'.format(message, error))
    with tempfile.NamedTemporaryFile(dir=str(path.parent), prefix=path.name + '.speedball-',
                                     suffix='.bak', delete=False) as backup:
        backup.write(original)
        backup.flush()
        os.fsync(backup.fileno())
    print('Backup:', backup.name)
    with tempfile.NamedTemporaryFile(dir=str(path.parent), delete=False) as output:
        try:
            output.write(updated)
            output.flush()
            os.fchown(output.fileno(), info.st_uid, info.st_gid)
            os.fchmod(output.fileno(), stat.S_IMODE(info.st_mode))
            os.fsync(output.fileno())
            if before_replace():
                os.replace(output.name, path)
        finally:
            if os.path.exists(output.name):
                os.unlink(output.name)


def check_platform(root):
    model = (root / 'proc/device-tree/model').read_text()
    release = {}
    for line in (root / 'etc/os-release').read_text().splitlines():
        key, _, value = line.partition('=')
        release[key] = value.strip('\"\'')
    arch = subprocess.check_output([root / 'usr/bin/dpkg', '--print-architecture'], text=True).strip()
    require(model.startswith('Raspberry Pi 4 Model B') and arch == 'armhf'
            and release.get('ID') == 'raspbian' and release.get('VERSION_ID') == '10',
            'Requires Raspberry Pi 4, RetroPie 4.8 and Raspbian 10 (Buster, armhf).')


def check_sdl_runtime(game, ldconfig, env):
    # The verified payload carries the lookup names from the pinned SDL build.
    # Reject an empty or mismatched list rather than silently weakening the probe.
    kmsdrm = (game / 'kmsdrm-symbols.txt').read_text(encoding='ascii').splitlines()
    for symbol in ('drmModeGetResources', 'drmModeSetCrtc', 'drmModePageFlip', 'drmModeSetCursor2',
                   'gbm_create_device', 'gbm_surface_create', 'gbm_surface_lock_front_buffer',
                   'gbm_surface_release_buffer'):
        require(symbol in kmsdrm, 'Incomplete SDL KMSDRM list: missing ' + symbol)
    libraries = {
        'libdrm.so.2': [s for s in kmsdrm if s.startswith('drm')],
        'libgbm.so.1': [s for s in kmsdrm if s.startswith('gbm_')],
        'libEGL.so.1': ('eglGetDisplay', 'eglInitialize', 'eglCreateContext', 'eglSwapBuffers'),
        'libGLESv2.so.2': ('glGetString', 'glCreateShader', 'glDrawArrays'),
        'libasound.so.2': ('snd_pcm_open', 'snd_pcm_hw_params', 'snd_pcm_writei'),
        'libudev.so.1': ('udev_new', 'udev_enumerate_scan_devices', 'udev_monitor_new_from_netlink'),
    }
    cache = subprocess.check_output([ldconfig, '-p'], text=True, env=env)
    available = {line.split()[0] for line in cache.splitlines() if '=>' in line}
    for name in libraries:
        require(name in available, 'Missing SDL runtime library: ' + name)
    for name, symbols in libraries.items():
        try:
            library = ctypes.CDLL(name, mode=os.RTLD_NOW | os.RTLD_LOCAL)
        except OSError as error:
            raise ValueError('Cannot load {}: {}'.format(name, error))
        for symbol in symbols:
            require(hasattr(library, symbol), 'Missing {} in {}'.format(symbol, name))
    return libraries


def stage_game(payload, checksum, stage, root, home):
    require(not payload.is_symlink() and payload.is_file(), 'Missing or unsafe speedball.tar.gz')
    # Verify and unpack a private snapshot, not a path that can change on removable media.
    snapshot = stage.parent / 'speedball.tar.gz'
    require(shutil.disk_usage(stage).free > payload.stat().st_size, 'Insufficient staging space')
    shutil.copyfile(payload, snapshot)
    require(digest(snapshot) == checksum, 'Wrong SHA-256. Recopy speedball.tar.gz and installer together.')
    with tarfile.open(snapshot, 'r:gz') as archive:
        # The old game stays in place; rollback only needs renames. Allow for block rounding,
        # directories, the manifest and launcher in addition to the uncompressed data.
        members = archive.getmembers()
        required = sum(m.size + 8192 for m in members) + 1024 * 1024
        require(shutil.disk_usage(stage).free >= required, 'Insufficient space for staged game')
        for member in members:
            name = Path(member.name)
            require(member.type in (tarfile.REGTYPE, tarfile.AREGTYPE) and not name.is_absolute()
                    and '..' not in name.parts and name.parts and name.parts[0] != MANIFEST,
                    'Unsafe archive member: ' + member.name)
            dest = stage / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            with archive.extractfile(member) as source, dest.open('xb') as output:
                shutil.copyfileobj(source, output)
            dest.chmod(0o755 if member.mode & 0o111 else 0o644)
    snapshot.unlink()
    executable = stage / 'speedball'
    require(executable.is_file() and os.access(executable, os.X_OK), 'Missing executable: speedball')
    env = dict(os.environ, LC_ALL='C', HOME=str(home))
    for key in ('LD_LIBRARY_PATH', 'LD_PRELOAD', 'LD_AUDIT'):
        env.pop(key, None)
    deps = subprocess.run([root / 'usr/bin/ldd', '-r', executable], stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, env=env, cwd=str(stage.parent))
    require(not deps.returncode and not any(msg in deps.stdout for msg in
            ('not found', 'undefined symbol', 'symbol lookup error', 'cannot open')),
            'Check system libraries: ' + deps.stdout)
    ldconfig = root / 'sbin/ldconfig'
    if root == Path('/') or ldconfig.is_file():
        check_sdl_runtime(stage, ldconfig, env)
    subprocess.run([executable, '--check-assets'], cwd=str(stage.parent), env=env, check=True)


def inventory(game):
    def fail(error):
        raise error  # An unreadable directory is not an empty directory.

    files = {}
    for folder, dirs, names in os.walk(game, onerror=fail):
        for name in dirs + names:
            path = Path(folder) / name
            mode = path.lstat().st_mode
            require(stat.S_ISDIR(mode) or stat.S_ISREG(mode), 'Unsafe path: ' + str(path))
            if path != game / MANIFEST:
                files[str(path.relative_to(game))] = None if stat.S_ISDIR(mode) else digest(path)
    return files


def matches_game(path, files, manifest):
    return (not path.is_symlink() and inventory(path) == files
            and (path / MANIFEST).read_bytes() == manifest)


def matches_launcher(path, checksum):
    return not path.is_symlink() and path.is_file() and digest(path) == checksum


@contextmanager
def transaction(parent):
    # Renames retain the old files on disk until the very last operation (XML) succeeds.
    work = Path(tempfile.mkdtemp(prefix='.speedball-', dir=str(parent)))
    undo = ExitStack()
    recovered = []

    def restore(source, target, unchanged):
        if os.path.lexists(target):
            require(not os.path.lexists(source), 'Restore manually from ' + str(work))
            target.rename(source)
            if unchanged is not None:
                recovered.append((source, unchanged))

    def move(source, target, unchanged=None):
        require(not os.path.lexists(target), 'Already exists: ' + str(target))
        # A signal may arrive between the successful syscall and its return to Python.
        undo.callback(restore, source, target, unchanged)
        source.rename(target)

    try:
        yield work, move
    except BaseException:
        undo.close()  # Restore the old installation before inspecting the withdrawn replacement.
        try:
            clean = all(unchanged(path) for path, unchanged in recovered)
        except (OSError, ValueError):
            clean = False  # Unreadable files or unexpected links must not be discarded.
        if clean:
            shutil.rmtree(work, ignore_errors=True)
        else:
            print('Changed files preserved for recovery in:', work, file=sys.stderr)
        raise
    shutil.rmtree(work, ignore_errors=True)


def install(args, checksum, launcher):
    root = args.sandbox.resolve(strict=True) if args.sandbox else Path('/')
    require(not args.sandbox or root != Path('/'), 'Use a disposable sandbox directory')
    home = root / 'home' if args.sandbox else Path.home()
    retro = home / 'RetroPie'
    game = retro / 'ports/speedball'
    script = retro / 'roms/ports/Speedball.sh'
    removing = args.action == 'uninstall'
    require(retro.is_dir() and retro.resolve() == retro, 'Check the RetroPie directory: ' + str(retro))
    for path in (game, script):
        require(path.resolve() == path and not path.is_symlink(), 'Unexpected link: ' + str(path))
    with ExitStack() as stack:
        fd = os.open(str(retro), os.O_RDONLY)
        stack.callback(os.close, fd)
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        manifest = game / MANIFEST
        old = {}
        if game.exists():
            require(manifest.is_file() and not manifest.is_symlink(), 'Not a Speedball install: ' + str(game))
            manifest_data = manifest.read_bytes()
            old = json.loads(manifest_data)
            require('speedball' in old['files'], 'Invalid ownership manifest')
        else:
            require(args.action == 'install', 'Speedball is not installed')
        owns_script = matches_launcher(script, old.get('launcher'))
        if not removing:
            check_platform(root)
            require(owns_script or not script.exists(), 'Move the unrecognized launcher aside: ' + str(script))
        cfg = active_config(root, home)
        original = cfg.read_bytes()
        owns_entry = old.get('entry') == str(cfg)
        if removing and script.parent.exists():
            owns_entry = owns_entry and all(p == script and owns_script for p in script.parent.iterdir())
        try:
            updated, created = edit_ports(original, script.parent, owns_entry, removing)
        except (ExpatError, ValueError) as error:
            raise ValueError('{}: {}. Repair es_systems.cfg and retry.'.format(cfg, error))

        game.parent.mkdir(exist_ok=True)
        with transaction(game.parent) as (work, move):
            saved = work / 'old-game'
            saved_script = work / 'old-launcher'
            if removing:
                files = inventory(game)
                expected = {}
                saved.mkdir()
                for name, value in files.items():
                    if value is not None and old['files'].get(name) == value:
                        expected[name] = value
                        for parent in Path(name).parents:
                            if parent.parts:
                                expected[str(parent)] = None
                        (saved / name).parent.mkdir(parents=True, exist_ok=True)
                        move(game / name, saved / name)
                move(manifest, saved / MANIFEST)
            else:
                staged = work / 'new'
                staged.mkdir()
                payload = args.installer.absolute().with_name('speedball.tar.gz')
                stage_game(payload, checksum, staged, root, home)
                new_script = work / 'Speedball.sh'
                new_script.write_text(launcher)
                new_script.chmod(0o755)
                state = dict(files=inventory(staged), launcher=digest(new_script),
                             entry=str(cfg) if created else None)
                new_manifest = json.dumps(state).encode()
                (staged / MANIFEST).write_bytes(new_manifest)
                # Unpacking can take minutes on a Pi. Check ownership at the swap,
                # not just when the user confirmed the operation.
                require(game.resolve() == game and script.resolve() == script, 'Install paths changed. Retry.')
                script.parent.mkdir(parents=True, exist_ok=True)
                if old:
                    expected = old['files']
                    move(game, saved)
            if owns_script:
                move(script, saved_script)

            def check_config():
                require(active_config(root, home) == cfg and cfg.read_bytes() == original,
                        'Configuration changed. Retry.')

            def before_replace():
                # Check the actual objects captured by rename, not their earlier pathnames.
                if old:
                    require(matches_game(saved, expected, manifest_data),
                            'Unrecognized or modified game files. Move them aside and retry.')
                if owns_script:
                    require(matches_launcher(saved_script, old['launcher']), 'Launcher changed. Retry.')
                check_config()
                if not removing:
                    # Publish only after validation. If XML commit fails, compare the
                    # withdrawn files with our in-memory snapshot, not a mutable manifest.
                    move(staged, game, lambda path: matches_game(path, state['files'], new_manifest))
                    move(new_script, script, lambda path: matches_launcher(path, state['launcher']))
                    check_config()
                # Ignore rather than queue signals through commit and cleanup: a pending
                # interrupt delivered on unmask must not report a committed update as failed.
                for sig in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
                    stack.callback(signal.signal, sig, signal.signal(sig, signal.SIG_IGN))
                return not (removing and script.parent.exists() and any(script.parent.iterdir()))

            write_config(cfg, original, updated, args.sandbox, before_replace)
        if removing:
            folders = [game / n for n, v in files.items() if v is None and n in old['files']]
            for folder in sorted(folders, reverse=True) + [game]:
                try:
                    folder.rmdir()
                except OSError:
                    pass  # Keep directories with unrelated content.


def interrupted(signum, frame):
    raise KeyboardInterrupt('Interrupted')


def dialog(*options):
    # By default both ESC and DIALOG_ERROR can exit with status 255.
    env = dict(os.environ, DIALOG_OK='0', DIALOG_CANCEL='1', DIALOG_ESC='255', DIALOG_ERROR='3')
    reply = subprocess.run(['dialog', '--stdout', '--title', 'Speedball', *options],
                           stdout=subprocess.PIPE, text=True, env=env)
    if reply.returncode in (1, 255):
        return None
    if reply.returncode:
        raise OSError('dialog exited with status {}'.format(reply.returncode))
    return reply.stdout.strip()


def main(checksum, launcher):
    actions = ('install', 'update', 'uninstall')
    parser = argparse.ArgumentParser()

    parser.add_argument('--sandbox', type=Path, help='Use a disposable fixture tree instead of the system')
    parser.add_argument('action', nargs='?', choices=actions)
    args = parser.parse_args(sys.argv[2:])
    args.installer = Path(sys.argv[1])
    interactive = not args.action and sys.stdin.isatty()
    retropie = args.installer.name == 'Install Speedball.sh' or args.installer.parent.name == 'retropiemenu'
    use_dialog = interactive and retropie and shutil.which('dialog')
    failed = False
    try:
        require(os.geteuid() != 0, 'Run as the player, not root or sudo.')
        if use_dialog:
            try:
                choice = dialog('--menu', 'Choose an action:', '0', '0', '3',
                                'install', 'Install or reinstall', 'update', 'Update', 'uninstall', 'Uninstall')
                if choice is None:
                    return
                if choice not in actions:
                    raise OSError('Invalid dialog selection')
                args.action = choice
                question = '{} Speedball?'.format(choice.capitalize())
                if dialog('--defaultno', '--yesno', question, '0', '0') is None:
                    return
            except OSError as error:
                print('Speedball: {}. Using text prompts.'.format(error), file=sys.stderr)
                use_dialog = False
        if not use_dialog:
            if not args.action:
                choice = input('Speedball: 1 Install, 2 Update, 3 Uninstall, Enter to cancel: ')
                if choice not in ('1', '2', '3'):
                    return
                args.action = actions[int(choice) - 1]
            answer = input('{} Speedball? [y/N] '.format(args.action.capitalize()))
            if answer.strip().lower() not in ('y', 'yes'):
                return
        with ExitStack() as signals:
            for sig in (signal.SIGHUP, signal.SIGTERM):
                signals.callback(signal.signal, sig, signal.signal(sig, interrupted))
            install(args, checksum, launcher)
        message = 'Speedball {} complete. Restart EmulationStation.'.format(args.action)
    except (OSError, ValueError, KeyError, TypeError, RuntimeError, EOFError, tarfile.TarError,
            subprocess.SubprocessError, KeyboardInterrupt) as error:
        failed = True
        message = 'Speedball stopped: {}'.format(str(error) or 'Interrupted')
    # Closing the result screen cannot change the transaction's outcome.
    with suppress(KeyboardInterrupt, EOFError, OSError):
        if use_dialog:
            try:
                dialog('--msgbox', message, '0', '0')
            except OSError:
                use_dialog = False
        print(message, file=sys.stderr if failed else sys.stdout)
        if interactive and not use_dialog:
            input('Press Enter to return.')
    if failed:
        sys.exit(1)
